#include "SizeObserver.h"
#include "utils/Logging.h"
#include <atomic>

namespace glass {

class SizeChangedHandler final : public IUnknown {
public:
    explicit SizeChangedHandler(std::shared_ptr<SizeObserver::State> state) : m_state(std::move(state)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** value) override {
        if (!value) {
            return E_POINTER;
        }
        *value = nullptr;
        constexpr IID handlerId = {
            0x1115b13c, 0x25d2, 0x480b, {0x89, 0xdc, 0xeb, 0x3d, 0xcb, 0xd6, 0xb7, 0xfa}};
        if (id == IID_IUnknown || id == handlerId) {
            *value = static_cast<IUnknown*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++m_references;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG count = --m_references;
        if (!count) {
            delete this;
        }
        return count;
    }
    virtual HRESULT STDMETHODCALLTYPE Invoke(IInspectable*, IInspectable*) noexcept {
        try {
            if (m_state->action) {
                m_state->action();
            }
            return S_OK;
        } catch (...) {
            return E_FAIL;
        }
    }

private:
    std::atomic<ULONG> m_references{1};
    std::shared_ptr<SizeObserver::State> m_state;
};

SizeObserver::~SizeObserver() {
    Reset();
}

HRESULT SizeObserver::Attach(const Element& element, std::function<void()> action) {
    Reset();
    ComPtr<xaml::IFrameworkElement> source;
    HRESULT hr = element.Resolve(xaml::FrameworkElementId, reinterpret_cast<void**>(source.GetAddressOf()));
    return FAILED(hr) ? hr : Attach(source.Get(), std::move(action));
}

HRESULT SizeObserver::Attach(IInspectable* element, std::function<void()> action) {
    Reset();
    if (!element) {
        return E_INVALIDARG;
    }
    ComPtr<xaml::IFrameworkElement> source;
    HRESULT hr =
        element->QueryInterface(xaml::FrameworkElementId, reinterpret_cast<void**>(source.GetAddressOf()));
    ComPtr<IWeakReferenceSource> weak;
    if (SUCCEEDED(hr)) {
        hr = source.As(&weak);
    }
    if (SUCCEEDED(hr)) {
        hr = weak->GetWeakReference(m_source.GetAddressOf());
    }
    if (FAILED(hr)) {
        return hr;
    }
    m_state = std::make_shared<State>(State{std::move(action)});
    ComPtr<SizeChangedHandler> handler;
    handler.Attach(new SizeChangedHandler(m_state));
    hr = source->add_SizeChanged(handler.Get(), &m_token);
    m_attached = SUCCEEDED(hr);
    if (FAILED(hr)) {
        Reset();
    }
    return hr;
}

void SizeObserver::Reset() {
    if (m_state) {
        m_state->action = {};
    }
    if (m_source && m_attached) {
        ComPtr<IInspectable> source;
        HRESULT hr = m_source->Resolve(xaml::FrameworkElementId, source.GetAddressOf());
        if (SUCCEEDED(hr) && source) {
            hr = static_cast<xaml::IFrameworkElement*>(source.Get())->remove_SizeChanged(m_token);
        }
        if (FAILED(hr)) {
            Log(L"Cannot detach size observer", hr);
        }
    }
    m_source.Reset();
    m_state.reset();
    m_token = 0;
    m_attached = false;
}

}
