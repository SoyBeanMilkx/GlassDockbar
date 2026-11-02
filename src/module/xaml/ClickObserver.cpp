#include "ClickObserver.h"
#include "utils/Logging.h"

namespace glass {

struct NativeButtonBase : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_ClickMode(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ClickMode(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPointerOver(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPressed(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Command(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Command(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CommandParameter(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CommandParameter(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Click(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Click(INT64 token) = 0;
};

namespace {

constexpr IID ButtonBaseId = {0xfa002c1a, 0x494e, 0x46cf, {0x91, 0xd4, 0xe1, 0x4a, 0x8d, 0x79, 0x86, 0x74}};
constexpr IID RoutedHandlerId = {
    0xa856e674, 0xb0b6, 0x4bc3, {0xbb, 0xa8, 0x1b, 0xa0, 0x6e, 0x40, 0xd4, 0xb5}};

}

ClickObserver::~ClickObserver() {
    Reset();
}

HRESULT ClickObserver::Attach(IInspectable* button, std::function<HRESULT()> action) {
    if (!button || !action) {
        return E_INVALIDARG;
    }
    Reset();
    ComPtr<NativeButtonBase> object;
    HRESULT hr = button->QueryInterface(ButtonBaseId, reinterpret_cast<void**>(object.GetAddressOf()));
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
    m_state = std::make_shared<CallbackState>(CallbackState{std::move(action)});
    ComPtr<Callback> callback;
    callback.Attach(new Callback(RoutedHandlerId, m_state));
    hr = object->add_Click(callback.Get(), &m_token);
    m_attached = SUCCEEDED(hr);
    if (FAILED(hr)) {
        Reset();
    }
    return hr;
}

void ClickObserver::Reset() {
    if (m_state) {
        m_state->action = {};
    }
    if (m_source && m_attached) {
        ComPtr<IInspectable> object;
        HRESULT hr = m_source->Resolve(ButtonBaseId, object.GetAddressOf());
        if (SUCCEEDED(hr) && object) {
            hr = static_cast<NativeButtonBase*>(object.Get())->remove_Click(m_token);
        }
        if (FAILED(hr)) {
            Log(L"Cannot detach click observer", hr);
        }
    }
    m_source.Reset();
    m_state.reset();
    m_attached = false;
    m_token = 0;
}

}
