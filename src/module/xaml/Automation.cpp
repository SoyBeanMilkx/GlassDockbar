#include "Automation.h"
#include "XamlGeometry.h"
#include <roapi.h>
#include <winstring.h>

namespace glass {

struct NativeAutomationPeer : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_EventsSource(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_EventsSource(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPattern(int pattern, IInspectable** result) = 0;
};

struct AutomationPeerStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE FromElement(xaml::IUIElement* element, NativeAutomationPeer** peer) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreatePeerForElement(xaml::IUIElement* element,
                                                           NativeAutomationPeer** peer) = 0;
};

struct NativeInvokeProvider : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Invoke() = 0;
};

struct NativeToggleProvider : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_ToggleState(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE Toggle() = 0;
};

namespace {

constexpr IID InvokeId = {0xf7d1a187, 0xb13c, 0x4540, {0xb0, 0x9e, 0x67, 0x78, 0xe2, 0xdc, 0x9b, 0xa5}};
constexpr IID ToggleId = {0x93b88290, 0x656f, 0x44f7, {0xae, 0xaf, 0x78, 0xb8, 0xf9, 0x44, 0xd0, 0x62}};

HRESULT GetPeer(const Element& element, ComPtr<NativeAutomationPeer>& peer) {
    ComPtr<xaml::IUIElement> object;
    HRESULT hr = element.Resolve(xaml::UIElementId, reinterpret_cast<void**>(object.GetAddressOf()));
    constexpr wchar_t type[] = L"Windows.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer";
    constexpr IID staticsId = {0xb9c0b997, 0x2820, 0x44a1, {0xa5, 0xa8, 0x9b, 0x80, 0x1e, 0xdc, 0x26, 0x9e}};
    HSTRING name = nullptr;
    if (SUCCEEDED(hr)) {
        hr = WindowsCreateString(type, std::size(type) - 1, &name);
    }
    ComPtr<AutomationPeerStatics> statics;
    if (SUCCEEDED(hr)) {
        hr = RoGetActivationFactory(name, staticsId, reinterpret_cast<void**>(statics.GetAddressOf()));
    }
    WindowsDeleteString(name);
    if (SUCCEEDED(hr)) {
        hr = statics->CreatePeerForElement(object.Get(), peer.GetAddressOf());
    }
    if (FAILED(hr) || !peer) {
        return FAILED(hr) ? hr : HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    }
    return S_OK;
}
}

HRESULT GetActivationProvider(const Element& element, ComPtr<IInspectable>& provider) {
    provider.Reset();
    ComPtr<NativeAutomationPeer> peer;
    HRESULT hr = GetPeer(element, peer);
    if (FAILED(hr))
        return hr;
    for (const auto& [kind, interfaceId] : {std::pair{0, InvokeId}, std::pair{15, ToggleId}}) {
        ComPtr<IInspectable> pattern;
        hr = peer->GetPattern(kind, pattern.GetAddressOf());
        if (SUCCEEDED(hr) && pattern &&
            SUCCEEDED(pattern->QueryInterface(interfaceId,
                                              reinterpret_cast<void**>(provider.ReleaseAndGetAddressOf())))) {
            return S_OK;
        }
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
}

HRESULT ActivateProvider(IInspectable* provider) {
    if (!provider) {
        return E_POINTER;
    }
    ComPtr<NativeInvokeProvider> invoke;
    HRESULT hr = provider->QueryInterface(InvokeId, reinterpret_cast<void**>(invoke.GetAddressOf()));
    if (SUCCEEDED(hr)) {
        return invoke->Invoke();
    }
    ComPtr<NativeToggleProvider> toggle;
    hr = provider->QueryInterface(ToggleId, reinterpret_cast<void**>(toggle.GetAddressOf()));
    return FAILED(hr) ? hr : toggle->Toggle();
}

HRESULT ActivateElement(const Element& element) {
    ComPtr<IInspectable> provider;
    HRESULT hr = GetActivationProvider(element, provider);
    return FAILED(hr) ? hr : ActivateProvider(provider.Get());
}

}
