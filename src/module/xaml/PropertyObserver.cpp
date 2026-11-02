#include "PropertyObserver.h"
#include "utils/Logging.h"

namespace glass {

struct DependencyObject2 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE RegisterPropertyChangedCallback(xaml::IDependencyProperty* property,
                                                                      IUnknown* callback, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterPropertyChangedCallback(xaml::IDependencyProperty* property,
                                                                        INT64 token) = 0;
};

namespace {

constexpr IID Object2Id = {0x29fed85d, 0x3d22, 0x43a1, {0xad, 0xd0, 0x17, 0x02, 0x7c, 0x08, 0xb2, 0x12}};
constexpr IID CallbackId = {0x45883d16, 0x27bf, 0x4bc1, {0xac, 0x26, 0x94, 0xc1, 0x60, 0x1f, 0x3a, 0x49}};

}

PropertyObserver::~PropertyObserver() {
    Reset();
}

HRESULT PropertyObserver::Attach(const Element& element, xaml::IDependencyProperty* property,
                                 std::function<void()> action) {
    if (!property || !action) {
        return E_INVALIDARG;
    }
    Reset();
    ComPtr<DependencyObject2> object;
    HRESULT hr = element.Resolve(Object2Id, reinterpret_cast<void**>(object.GetAddressOf()));
    ComPtr<IWeakReferenceSource> weak;
    if (SUCCEEDED(hr)) {
        hr = object.As(&weak);
    }
    if (SUCCEEDED(hr)) {
        hr = weak->GetWeakReference(m_source.GetAddressOf());
    }
    if (FAILED(hr)) {
        return hr;
    }
    m_property = property;
    m_state = std::make_shared<CallbackState>(CallbackState{[action = std::move(action)] {
        action();
        return S_OK;
    }});
    ComPtr<Callback> callback;
    callback.Attach(new Callback(CallbackId, m_state));
    hr = object->RegisterPropertyChangedCallback(property, callback.Get(), &m_token);
    m_attached = SUCCEEDED(hr);
    if (FAILED(hr)) {
        Reset();
    }
    return hr;
}

void PropertyObserver::Reset() {
    if (m_state) {
        m_state->action = {};
    }
    if (m_source && m_attached) {
        ComPtr<IInspectable> object;
        HRESULT hr = m_source->Resolve(Object2Id, object.GetAddressOf());
        if (SUCCEEDED(hr) && object) {
            hr = static_cast<DependencyObject2*>(object.Get())
                     ->UnregisterPropertyChangedCallback(m_property.Get(), m_token);
        }
        if (FAILED(hr)) {
            Log(L"Cannot detach property observer", hr);
        }
    }
    m_source.Reset();
    m_property.Reset();
    m_state.reset();
    m_attached = false;
    m_token = 0;
}

}
