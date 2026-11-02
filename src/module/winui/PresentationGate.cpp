#include "PresentationGate.h"
#include <dwmapi.h>

namespace glass::winui {
namespace abi {
constexpr IID ICompositionTargetStaticsId{
    0x12a4be6f, 0x6db1, 0x5165, {0xb6, 0x22, 0xd5, 0x7a, 0xb7, 0x82, 0x74, 0x5b}};
struct ICompositionTargetStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE add_Rendering(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Rendering(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Rendered(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Rendered(INT64) = 0;
};
}
namespace {
constexpr IID RenderedHandlerId{0x19a913f7, 0x9793, 0x5d2e, {0xb9, 0x89, 0x7e, 0xe2, 0x6c, 0x26, 0x3a, 0x2e}};
}

PresentationGate::PresentationGate(HWND dispatcher) : m_dispatcher(dispatcher) {}
PresentationGate::~PresentationGate() {
    for (auto& [window, state] : m_windows)
        state.deadline = 0;
    Reveal(false);
}

void PresentationGate::Opening(HWND window) {
    if (m_windows.contains(window))
        return;
    DWORD cloaked = 0;
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked)
        return;
    if (!m_rendering) {
        ComPtr<abi::ICompositionTargetStatics> rendering;
        HRESULT hr = Factory(L"Microsoft.UI.Xaml.Media.CompositionTarget", abi::ICompositionTargetStaticsId,
                             reinterpret_cast<void**>(rendering.GetAddressOf()));
        if (FAILED(hr))
            return;
        m_callback = std::make_shared<CallbackState>();
        m_callback->action = [this] {
            Reveal(true);
            return S_OK;
        };
        ComPtr<Callback> callback;
        callback.Attach(new Callback(RenderedHandlerId, m_callback));
        if (FAILED(rendering->add_Rendered(callback.Get(), &m_token))) {
            m_callback.reset();
            return;
        }
        m_rendering = rendering;
    }
    BOOL cloak = TRUE;
    if (SUCCEEDED(DwmSetWindowAttribute(window, DWMWA_CLOAK, &cloak, sizeof(cloak)))) {
        m_windows.emplace(window, Pending{GetTickCount64() + 250});
        if (!SetTimer(m_dispatcher, Timer(), 50, nullptr))
            m_windows[window].deadline = 0;
    }
    Reveal(false);
}

void PresentationGate::Ready(HWND window) {
    if (auto entry = m_windows.find(window); entry != m_windows.end())
        entry->second.ready = true;
}

void PresentationGate::Tick() {
    Reveal(false);
}

void PresentationGate::Reveal(bool rendered) {
    auto now = GetTickCount64();
    std::erase_if(m_windows, [&](auto& entry) {
        if (!(rendered && entry.second.ready) && now < entry.second.deadline && IsWindow(entry.first))
            return false;
        BOOL cloak = FALSE;
        DwmSetWindowAttribute(entry.first, DWMWA_CLOAK, &cloak, sizeof(cloak));
        return true;
    });
    if (m_windows.empty()) {
        KillTimer(m_dispatcher, Timer());
        if (m_callback)
            m_callback->action = {};
        if (m_rendering && m_token) {
            ComPtr<abi::ICompositionTargetStatics> rendering;
            if (SUCCEEDED(Query(m_rendering.Get(), abi::ICompositionTargetStaticsId, rendering)))
                rendering->remove_Rendered(m_token);
        }
        m_token = 0;
        m_rendering.Reset();
        m_callback.reset();
    }
}
}
