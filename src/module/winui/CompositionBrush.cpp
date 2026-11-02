#include "CompositionBrush.h"
#include "Element.h"
#include <atomic>
#include <iterator>
#include <winstring.h>

namespace glass::winui {
namespace abi {
constexpr IID IBrushOverridesId{0x8881b559, 0x54a0, 0x56c4, {0xa7, 0x9a, 0x13, 0x51, 0x52, 0xfb, 0x1d, 0xfa}};
struct IBrushOverrides : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE OnConnected() = 0;
    virtual HRESULT STDMETHODCALLTYPE OnDisconnected() = 0;
};
}

class CompositionBrush final : public abi::IBrushOverrides {
public:
    HRESULT Initialize(IInspectable* composition, IInspectable** brush) {
        ComPtr<abi::IXamlCompositionBrushBaseFactory> factory;
        HRESULT hr = Factory(L"Microsoft.UI.Xaml.Media.XamlCompositionBrushBase",
                             abi::IXamlCompositionBrushBaseFactoryId,
                             reinterpret_cast<void**>(factory.GetAddressOf()));
        ComPtr<IInspectable> base;
        if (SUCCEEDED(hr))
            hr = factory->CreateInstance(static_cast<abi::IBrushOverrides*>(this),
                                         reinterpret_cast<void**>(m_inner.GetAddressOf()),
                                         reinterpret_cast<void**>(base.GetAddressOf()));
        ComPtr<abi::IXamlCompositionBrushBaseProtected> properties;
        if (SUCCEEDED(hr))
            hr = Query(m_inner.Get(), abi::IXamlCompositionBrushBaseProtectedId, properties);
        if (SUCCEEDED(hr))
            hr = properties->put_CompositionBrush(composition);
        return FAILED(hr) ? hr : m_inner->QueryInterface(abi::IBrushId, reinterpret_cast<void**>(brush));
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** result) override {
        if (!result)
            return E_POINTER;
        *result = nullptr;
        if (id == IID_IUnknown || id == __uuidof(IInspectable) || id == abi::IBrushOverridesId) {
            *result = static_cast<abi::IBrushOverrides*>(this);
            AddRef();
            return S_OK;
        }
        return m_inner ? m_inner->QueryInterface(id, result) : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++m_refs;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        auto refs = --m_refs;
        if (!refs)
            delete this;
        return refs;
    }
    HRESULT STDMETHODCALLTYPE GetIids(ULONG* count, IID** ids) override {
        if (!count || !ids)
            return E_POINTER;
        *count = 0;
        *ids = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeClassName(HSTRING* name) override {
        constexpr wchar_t type[] = L"GlassDockbar.MenuBrush";
        return WindowsCreateString(type, std::size(type) - 1, name);
    }
    HRESULT STDMETHODCALLTYPE GetTrustLevel(TrustLevel* trust) override {
        if (!trust)
            return E_POINTER;
        *trust = BaseTrust;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnConnected() override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDisconnected() override {
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
    ComPtr<IInspectable> m_inner;
};

HRESULT CreateCompositionBrush(IInspectable* composition, IInspectable** brush) {
    if (!composition || !brush)
        return E_POINTER;
    *brush = nullptr;
    auto instance = new (std::nothrow) CompositionBrush;
    if (!instance)
        return E_OUTOFMEMORY;
    HRESULT hr = instance->Initialize(composition, brush);
    instance->Release();
    return hr;
}
}
