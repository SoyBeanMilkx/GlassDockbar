#include "UiSession.h"
#include "diag/Log.h"
#include "module/elements/ElementTree.h"
#include "xaml/UiTasks.h"
#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace glass {
namespace {

constexpr UINT UpdateMessage = WM_APP + 1;
constexpr UINT ConfigureMessage = WM_APP + 2;
constexpr UINT QueryMessage = WM_APP + 3;
constexpr UINT ClearMessage = WM_APP + 4;
constexpr UINT ActionMessage = WM_APP + 5;
enum class Metric { Frames, Styled, Failures, Elements, Created, Removed };
std::mutex stateMutex;
Settings currentSettings;
std::uint32_t currentFlags = EffectFlags;
bool enabled = false;
thread_local UiSession* current = nullptr;

HRESULT Send(HWND window, UINT message, WPARAM parameter, DWORD_PTR& result) {
    if (!SendMessageTimeoutW(window, message, parameter, static_cast<LPARAM>(diag::Current().operation),
                             SMTO_ABORTIFHUNG | SMTO_BLOCK, 1500, &result)) {
        return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }
    return S_OK;
}

} // namespace

UiSession& UiSession::Current() {
    if (!current) {
        current = new UiSession();
    }
    return *current;
}

UiSession::UiSession() : m_effects(m_elements, [this] { ScheduleUpdate(); }) {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&WindowProc), &module);
    WNDCLASSEXW type{};
    type.cbSize = sizeof(type);
    type.lpfnWndProc = WindowProc;
    type.hInstance = module;
    auto name = L"GlassDockbar.UiSession." + std::to_wstring(reinterpret_cast<ULONG_PTR>(module));
    type.lpszClassName = name.c_str();
    if (!RegisterClassExW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw std::runtime_error("Cannot register UI session");
    }
    HWND window =
        CreateWindowExW(0, type.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, module, this);
    if (!window) {
        throw std::runtime_error("Cannot create UI session");
    }
    m_window = window;
    m_elements.Subscribe([this](auto change, const auto& element) {
        m_treeDirty = true;
        m_created += change == ElementChange::Added;
        m_removed += change == ElementChange::Removing;
        if (change == ElementChange::Removing) {
            ElementInfo info;
            if (SUCCEEDED(element.Describe(info))) {
                m_lifetime.Retire(info.source);
            }
        }
        ScheduleUpdate();
    });
    UiTasks::Register(window, ActionMessage);
}

UiSession::~UiSession() {
    UiTasks::Remove(m_window);
    current = nullptr;
}

void UiSession::ScheduleUpdate() {
    if (!m_pending) {
        m_pending = PostMessageW(m_window, UpdateMessage, 0, 0) != FALSE;
    }
}

HRESULT UiSession::Update(bool reset) {
    Settings settings;
    bool apply;
    std::uint32_t flags;
    {
        std::lock_guard lock(stateMutex);
        settings = currentSettings;
        apply = enabled;
        flags = currentFlags;
    }
    m_elements.Prune(std::exchange(m_treeDirty, false) || reset || FAILED(m_lastResult));
    HRESULT hr = S_OK;
    if (reset || !apply)
        hr = m_effects.Restore();
    if (apply)
        hr = m_effects.Apply(settings, flags, hr);
    FlushRetired();
    if (FAILED(hr) && hr != m_lastResult) {
        Log(L"UI effects update failed", hr);
    }
    m_lastResult = hr;
    return hr;
}

void UiSession::FlushRetired() {
    m_lifetime.Flush([this](auto source) { return m_elements.ContainsSource(source); });
    m_elements.ReleaseRetired();
}

void UiSession::OnTreeChange(IXamlDiagnostics* diagnostics, ParentChildRelation relation,
                             VisualElement element, VisualMutationType mutation) {
    m_lifetime.Attach(diagnostics);
    if (mutation == Add) {
        ComPtr<IInspectable> object;
        HRESULT hr = diagnostics->GetIInspectableFromHandle(element.Handle, object.GetAddressOf());
        if (FAILED(hr)) {
            Log(L"Cannot resolve visual tree element", hr);
        }
        m_elements.Add(element.Handle, relation.Parent, relation.ChildIndex,
                       element.Type ? element.Type : L"", element.Name ? element.Name : L"", object.Get());
    } else {
        m_elements.Remove(element.Handle);
    }
}

LRESULT CALLBACK UiSession::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<UiSession*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        self = static_cast<UiSession*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    try {
        if (self && (message == UpdateMessage || message == ConfigureMessage)) {
            diag::Activity activity({static_cast<std::uint64_t>(lParam), 0});
            self->m_pending = false;
            if (message == ConfigureMessage && static_cast<Command>(wParam) == Command::Dump) {
                self->m_elements.Prune();
                return static_cast<LRESULT>(SaveElementTree(self->m_elements));
            }
            return static_cast<LRESULT>(self->Update(message == ConfigureMessage));
        }
        if (self && message == QueryMessage) {
            switch (static_cast<Metric>(wParam)) {
            case Metric::Frames:
                return self->m_effects.FrameCount();
            case Metric::Styled:
                return self->m_effects.StyledCount();
            case Metric::Failures:
                return self->m_effects.Failures() + (FAILED(self->m_lastResult) ? 1 : 0);
            case Metric::Elements:
                return static_cast<LRESULT>(self->m_elements.Find().size());
            case Metric::Created:
                return self->m_created;
            case Metric::Removed:
                return self->m_removed;
            }
        }
        if (self && message == ClearMessage) {
            HRESULT hr = self->m_effects.Restore();
            if (SUCCEEDED(hr)) {
                self->FlushRetired();
                // Live native elements must keep their diagnostic handles for the next subscription.
                self->m_lifetime.Reset();
                self->m_elements.Clear();
                self->m_elements.ReleaseRetired();
            }
            return static_cast<LRESULT>(hr);
        }
        if (self && message == ActionMessage) {
            UiTasks::Dispatch(window, wParam);
            return 0;
        }
        if (self && message == WM_NCDESTROY) {
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            if (self->m_window == window) {
                delete self;
            }
        }
    } catch (...) {
        Log(L"UI dispatch failed", E_FAIL);
        return static_cast<LRESULT>(E_FAIL);
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

Response UiSession::Configure(const Request& request) {
    Response response;
    {
        std::lock_guard lock(stateMutex);
        if (request.command == Command::Enable || request.command == Command::Observe ||
            request.command == Command::Disable) {
            enabled = request.command == Command::Enable;
            currentSettings = request.settings;
            currentFlags = request.flags;
        }
        response.enabled = enabled;
    }
    for (const auto& route : UiTasks::Routes()) {
        DWORD_PTR value = 0;
        if (request.command != Command::Status) {
            HRESULT hr = Send(route.window, ConfigureMessage, static_cast<WPARAM>(request.command), value);
            if (FAILED(hr) && !route.Alive()) {
                continue;
            }
            if (SUCCEEDED(hr)) {
                hr = static_cast<HRESULT>(value);
            }
            if (FAILED(hr)) {
                diag::Write(diag::Level::Error, "ui", "configure", diag::Code::HResult(hr),
                            L"target_tid=" + std::to_wstring(route.threadId));
                response.result = hr;
                ++response.failures;
            }
        }
        std::uint32_t* metrics[]{&response.taskbars, &response.styledElements, &response.failures,
                                 &response.elements, &response.created,        &response.removed};
        for (unsigned i = 0; i < std::size(metrics); ++i) {
            if (SUCCEEDED(Send(route.window, QueryMessage, i, value))) {
                *metrics[i] += static_cast<std::uint32_t>(value);
            } else {
                if (route.Alive()) {
                    response.result = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
                    ++response.failures;
                }
                break;
            }
        }
    }
    if ((request.command == Command::Enable || request.command == Command::Observe) &&
        SUCCEEDED(response.result) && !response.taskbars) {
        response.result = S_FALSE;
    }
    return response;
}

HRESULT UiSession::ClearElements() {
    HRESULT result = S_OK;
    for (const auto& route : UiTasks::Routes()) {
        DWORD_PTR value = 0;
        HRESULT hr = Send(route.window, ClearMessage, 0, value);
        if (FAILED(hr) && !route.Alive()) {
            continue;
        }
        if (FAILED(hr) || FAILED(static_cast<HRESULT>(value))) {
            result = FAILED(hr) ? hr : static_cast<HRESULT>(value);
        }
    }
    return result;
}

} // namespace glass
