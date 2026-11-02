#include "UiDispatcher.h"
#include "module/elements/ElementTree.h"
#include "utils/Logging.h"
#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace glass {
namespace {

constexpr UINT UpdateMessage = WM_APP + 1;
constexpr UINT ConfigureMessage = WM_APP + 2;
constexpr UINT QueryMessage = WM_APP + 3;
constexpr UINT ClearMessage = WM_APP + 4;
constexpr UINT ActionMessage = WM_APP + 5;
enum class Metric { Frames, Styled, Failures, Elements, Created, Removed };
struct Action {
    DWORD threadId;
    std::function<void()> callback;
};
struct Route {
    HWND window;
    DWORD threadId;
};

std::mutex stateMutex;
Settings currentSettings;
bool enabled = false;
std::vector<Route> routes;
std::unordered_map<std::uintptr_t, Action> actions;
std::uintptr_t nextAction = 0;
thread_local UiDispatcher* current = nullptr;

bool Alive(const Route& route) {
    DWORD processId = 0;
    return GetWindowThreadProcessId(route.window, &processId) == route.threadId &&
           processId == GetCurrentProcessId();
}

std::vector<Route> Routes() {
    std::lock_guard lock(stateMutex);
    std::erase_if(routes, [](const auto& route) { return !Alive(route); });
    std::erase_if(actions, [](const auto& entry) {
        return std::none_of(routes.begin(), routes.end(),
                            [&](const auto& route) { return route.threadId == entry.second.threadId; });
    });
    return routes;
}

HRESULT Send(HWND window, UINT message, WPARAM parameter, DWORD_PTR& result) {
    if (!SendMessageTimeoutW(window, message, parameter, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 1500, &result)) {
        return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }
    return S_OK;
}

} // namespace

UiDispatcher& UiDispatcher::Current() {
    if (!current) {
        current = new UiDispatcher();
    }
    return *current;
}

UiDispatcher::UiDispatcher()
    : m_taskbar(m_elements, [this] { ScheduleUpdate(); }),
      m_quickSettings(m_elements, [this] { ScheduleUpdate(); }),
      m_notificationCenter(m_elements, [this] { ScheduleUpdate(); }),
      m_startMenu(m_elements, [this] { ScheduleUpdate(); }),
      m_searchPanel(m_elements, [this] { ScheduleUpdate(); }) {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&WindowProc), &module);
    WNDCLASSEXW type{};
    type.cbSize = sizeof(type);
    type.lpfnWndProc = WindowProc;
    type.hInstance = module;
    auto name = L"GlassDockbar.UiDispatcher." + std::to_wstring(reinterpret_cast<ULONG_PTR>(module));
    type.lpszClassName = name.c_str();
    if (!RegisterClassExW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw std::runtime_error("Cannot register UI dispatcher");
    }
    HWND window =
        CreateWindowExW(0, type.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, module, this);
    if (!window) {
        throw std::runtime_error("Cannot create UI dispatcher");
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
    std::lock_guard lock(stateMutex);
    routes.push_back({window, GetCurrentThreadId()});
}

UiDispatcher::~UiDispatcher() {
    std::lock_guard lock(stateMutex);
    std::erase_if(routes, [this](const auto& route) { return route.window == m_window; });
    std::erase_if(actions, [](const auto& entry) { return entry.second.threadId == GetCurrentThreadId(); });
    current = nullptr;
}

void UiDispatcher::ScheduleUpdate() {
    if (!m_pending) {
        m_pending = PostMessageW(m_window, UpdateMessage, 0, 0) != FALSE;
    }
}

HRESULT UiDispatcher::Update(bool reset) {
    Settings settings;
    bool apply;
    {
        std::lock_guard lock(stateMutex);
        settings = currentSettings;
        apply = enabled;
    }
    m_elements.Prune(std::exchange(m_treeDirty, false) || reset || FAILED(m_lastResult));
    HRESULT hr = S_OK;
    if (reset || !apply) {
        hr = m_taskbar.Restore();
        HRESULT notification = m_notificationCenter.Restore();
        if (FAILED(notification))
            hr = notification;
        HRESULT shell = m_quickSettings.Restore();
        if (FAILED(shell))
            hr = shell;
        HRESULT start = m_startMenu.Restore();
        if (FAILED(start))
            hr = start;
        HRESULT search = m_searchPanel.Restore();
        if (FAILED(search))
            hr = search;
    }
    if (SUCCEEDED(hr) && apply) {
        hr = m_taskbar.Apply(settings);
        HRESULT notification = m_notificationCenter.Apply(settings);
        if (FAILED(notification))
            hr = notification;
        HRESULT shell = m_quickSettings.Apply(settings);
        if (FAILED(shell))
            hr = shell;
        HRESULT start = m_startMenu.Apply(settings);
        if (FAILED(start))
            hr = start;
        HRESULT search = m_searchPanel.Apply(settings);
        if (FAILED(search))
            hr = search;
    }
    FlushRetired();
    if (FAILED(hr) && hr != m_lastResult) {
        Log(L"Taskbar update failed", hr);
    }
    m_lastResult = hr;
    return hr;
}

void UiDispatcher::FlushRetired() {
    m_lifetime.Flush([this](auto source) { return m_elements.ContainsSource(source); });
    m_elements.ReleaseRetired();
}

void UiDispatcher::OnTreeChange(IXamlDiagnostics* diagnostics, ParentChildRelation relation,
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

LRESULT CALLBACK UiDispatcher::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<UiDispatcher*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        self = static_cast<UiDispatcher*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    try {
        if (self && (message == UpdateMessage || message == ConfigureMessage)) {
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
                return self->m_taskbar.FrameCount() + self->m_quickSettings.Count() +
                       self->m_notificationCenter.Count() + self->m_startMenu.Count() + self->m_searchPanel.Count();
            case Metric::Styled:
                return self->m_taskbar.StyledCount() + self->m_quickSettings.Count() +
                       self->m_notificationCenter.Count() + self->m_startMenu.Count() + self->m_searchPanel.Count();
            case Metric::Failures:
                return self->m_taskbar.Failures() + (FAILED(self->m_lastResult) ? 1 : 0);
            case Metric::Elements:
                return static_cast<LRESULT>(self->m_elements.Find().size());
            case Metric::Created:
                return self->m_created;
            case Metric::Removed:
                return self->m_removed;
            }
        }
        if (self && message == ClearMessage) {
            HRESULT hr = self->m_taskbar.Restore();
            HRESULT notification = self->m_notificationCenter.Restore();
            if (FAILED(notification))
                hr = notification;
            HRESULT shell = self->m_quickSettings.Restore();
            if (FAILED(shell))
                hr = shell;
            HRESULT start = self->m_startMenu.Restore();
            if (FAILED(start))
                hr = start;
            HRESULT search = self->m_searchPanel.Restore();
            if (FAILED(search))
                hr = search;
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
            std::function<void()> action;
            {
                std::lock_guard lock(stateMutex);
                auto found = actions.find(wParam);
                if (found != actions.end()) {
                    action = std::move(found->second.callback);
                    actions.erase(found);
                }
            }
            if (action) {
                action();
            }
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

Response UiDispatcher::Configure(const Request& request) {
    Response response;
    {
        std::lock_guard lock(stateMutex);
        if (request.command == Command::Enable || request.command == Command::Observe ||
            request.command == Command::Disable) {
            enabled = request.command == Command::Enable;
            currentSettings = request.settings;
        }
        response.enabled = enabled;
    }
    for (const auto& route : Routes()) {
        DWORD_PTR value = 0;
        if (request.command != Command::Status) {
            HRESULT hr = Send(route.window, ConfigureMessage, static_cast<WPARAM>(request.command), value);
            if (FAILED(hr) && !Alive(route)) {
                continue;
            }
            if (SUCCEEDED(hr)) {
                hr = static_cast<HRESULT>(value);
            }
            if (FAILED(hr)) {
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
                if (Alive(route)) {
                    response.result = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
                    ++response.failures;
                }
                break;
            }
        }
    }
    if ((request.command == Command::Enable || request.command == Command::Observe) &&
        SUCCEEDED(response.result) && !response.taskbars) {
        response.result = HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }
    return response;
}

HRESULT UiDispatcher::ClearElements() {
    HRESULT result = S_OK;
    for (const auto& route : Routes()) {
        DWORD_PTR value = 0;
        HRESULT hr = Send(route.window, ClearMessage, 0, value);
        if (FAILED(hr) && !Alive(route)) {
            continue;
        }
        if (FAILED(hr) || FAILED(static_cast<HRESULT>(value))) {
            result = FAILED(hr) ? hr : static_cast<HRESULT>(value);
        }
    }
    return result;
}

HRESULT UiDispatcher::Post(DWORD threadId, std::function<void()> action) {
    if (!action) {
        return E_INVALIDARG;
    }
    std::lock_guard lock(stateMutex);
    auto target = std::find_if(routes.begin(), routes.end(), [threadId](const auto& route) {
        return route.threadId == threadId && Alive(route);
    });
    if (target == routes.end()) {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    auto id = ++nextAction;
    actions.emplace(id, Action{threadId, std::move(action)});
    if (!PostMessageW(target->window, ActionMessage, id, 0)) {
        actions.erase(id);
        return HRESULT_FROM_WIN32(GetLastError());
    }
    return S_OK;
}

} // namespace glass
