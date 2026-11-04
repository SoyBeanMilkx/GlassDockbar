#include "SurfaceFrame.h"
#include "material/Appearance.h"
#include "utils/Logging.h"
#include <array>
#include <string_view>
#include <winstring.h>

namespace glass::winui {
namespace abi {
constexpr IID DependencyId{0xe7beaee7, 0x160e, 0x50f7, {0x87, 0x89, 0xd6, 0x34, 0x63, 0xf9, 0x79, 0xfa}};
struct Dependency : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetValue(void*, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetValue(void*, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE ClearValue(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReadLocalValue(void*, void**) = 0;
};
constexpr IID PropertyStaticsId{0x61ddc651, 0x0383, 0x5d6f, {0x98, 0xce, 0x5c, 0x04, 0x6a, 0xaa, 0xaa, 0x8f}};
struct PropertyStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_UnsetValue(void**) = 0;
};
constexpr IID BorderStaticsId{0x9385cd66, 0xc178, 0x5176, {0xb4, 0xa5, 0x16, 0x0e, 0x00, 0xe9, 0x39, 0x35}};
struct BorderStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_BorderBrushProperty(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderThicknessProperty(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BackgroundProperty(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BackgroundSizingProperty(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CornerRadiusProperty(void**) = 0;
};
constexpr IID GridStaticsId{0xef9cf81d, 0xa431, 0x50f4, {0xab, 0xf5, 0x30, 0x23, 0xfe, 0x44, 0x77, 0x04}};
struct GridStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_BackgroundSizingProperty(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderBrushProperty(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderThicknessProperty(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CornerRadiusProperty(void**) = 0;
};
constexpr IID BindingId{0x4c023916, 0x37bc, 0x5b07, {0xbc, 0x9d, 0x15, 0xc5, 0x47, 0xbd, 0x9b, 0x26}};
struct BindingExpression : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_DataItem(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ParentBinding(void**) = 0;
};
constexpr IID BindingStaticsId{0x1e1bdbd3, 0xfca5, 0x5c85, {0xb8, 0x7d, 0xb5, 0x04, 0xcd, 0x8f, 0xa8, 0xac}};
struct BindingStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE SetBinding(void*, void*, void*) = 0;
};
constexpr IID ReaderId{0x82a4cd9e, 0x435e, 0x5aeb, {0x8c, 0x4f, 0x30, 0x0c, 0xec, 0xe4, 0x5c, 0xae}};
struct Reader : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Load(HSTRING, IInspectable**) = 0;
};
}
namespace {
HRESULT TemplateBinding(const wchar_t* property, ComPtr<IInspectable>& binding) {
    ComPtr<abi::Reader> reader;
    HRESULT hr = Factory(L"Microsoft.UI.Xaml.Markup.XamlReader", abi::ReaderId,
                         reinterpret_cast<void**>(reader.GetAddressOf()));
    if (FAILED(hr))
        return hr;
    std::wstring markup = L"<Binding xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" "
                          L"RelativeSource=\"{RelativeSource TemplatedParent}\" Path=\"";
    markup += property;
    markup += L"\"/>";
    HSTRING text = nullptr;
    hr = WindowsCreateString(markup.c_str(), static_cast<UINT32>(markup.size()), &text);
    if (SUCCEEDED(hr))
        hr = reader->Load(text, binding.GetAddressOf());
    WindowsDeleteString(text);
    return hr;
}

struct Property {
    ComPtr<abi::Dependency> object;
    ComPtr<IInspectable> key, original, binding;
    ComPtr<abi::BindingStatics> bindings;
    bool unset = false, applied = false;

    HRESULT Save(IInspectable* element, IInspectable* property, IInspectable* unsetValue,
                 const wchar_t* name) {
        key = property;
        HRESULT hr = Query(element, abi::DependencyId, object);
        if (SUCCEEDED(hr))
            hr = object->ReadLocalValue(key.Get(), reinterpret_cast<void**>(original.GetAddressOf()));
        unset = original.Get() == unsetValue;
        HSTRING type = nullptr;
        if (SUCCEEDED(hr) && original && SUCCEEDED(original->GetRuntimeClassName(&type))) {
            const auto text = WindowsGetStringRawBuffer(type, nullptr);
            bool expression = text && std::wstring_view(text) == L"Microsoft.UI.Xaml.Data.BindingExpression";
            bool templated =
                text && std::wstring_view(text) == L"Microsoft.UI.Xaml.Data.BindingExpressionBase";
            WindowsDeleteString(type);
            if (expression) {
                ComPtr<abi::BindingExpression> value;
                hr = Query(original.Get(), abi::BindingId, value);
                if (SUCCEEDED(hr))
                    hr = value->get_ParentBinding(reinterpret_cast<void**>(binding.GetAddressOf()));
            }
            // TemplateBinding expressions cannot be queried as IBindingExpression or
            // reattached with SetValue. Restore their link to the template owner instead.
            if (templated)
                hr = TemplateBinding(name, binding);
        }
        // Optimized template bindings can expose no local value while still
        // providing an effective brush. Preserve that source link as well.
        if (SUCCEEDED(hr) && !original && !unset) {
            ComPtr<IInspectable> effective;
            hr = object->GetValue(key.Get(), reinterpret_cast<void**>(effective.GetAddressOf()));
            if (SUCCEEDED(hr) && effective)
                hr = TemplateBinding(name, binding);
        }
        if (SUCCEEDED(hr) && binding)
            hr = Factory(L"Microsoft.UI.Xaml.Data.BindingOperations", abi::BindingStaticsId,
                         reinterpret_cast<void**>(bindings.GetAddressOf()));
        return hr;
    }
    ~Property() {
        if (!applied)
            return;
        HRESULT hr;
        if (binding)
            hr = bindings->SetBinding(object.Get(), key.Get(), binding.Get());
        else if (unset)
            hr = object->ClearValue(key.Get());
        else
            hr = object->SetValue(key.Get(), original.Get());
        if (FAILED(hr))
            Log(L"Cannot restore native frame property", hr);
    }
};
}

struct SurfaceFrame::State {
    std::array<Property, 3> properties;
    ComPtr<IInspectable> element;
    double radius = 0;
};

SurfaceFrame::SurfaceFrame() = default;
SurfaceFrame::~SurfaceFrame() = default;

HRESULT SurfaceFrame::Apply(IInspectable* element, Role role) {
    // Native popup visuals own input routing; antialias only our material pixels.
    double radius = material::CornerRadius(SurfaceCorner::Menu);
    if (m_state && m_state->element.Get() == element && m_state->radius == radius)
        return S_OK;
    Restore();
    auto state = std::make_unique<State>();
    state->element = element;
    state->radius = radius;
    ComPtr<abi::IBorder> border;
    ComPtr<abi::IGrid> grid;
    ComPtr<IInspectable> stroke, sizing, corner, unset;
    ComPtr<abi::PropertyStatics> properties;
    HRESULT hr = Factory(L"Microsoft.UI.Xaml.DependencyProperty", abi::PropertyStaticsId,
                         reinterpret_cast<void**>(properties.GetAddressOf()));
    if (SUCCEEDED(hr))
        hr = properties->get_UnsetValue(reinterpret_cast<void**>(unset.GetAddressOf()));
    if (SUCCEEDED(hr) && SUCCEEDED(Query(element, abi::IBorderId, border))) {
        ComPtr<abi::BorderStatics> factory;
        hr = Factory(L"Microsoft.UI.Xaml.Controls.Border", abi::BorderStaticsId,
                     reinterpret_cast<void**>(factory.GetAddressOf()));
        if (SUCCEEDED(hr))
            hr = factory->get_BorderBrushProperty(reinterpret_cast<void**>(stroke.GetAddressOf()));
        if (SUCCEEDED(hr) && role == Role::Material)
            hr = factory->get_BackgroundSizingProperty(reinterpret_cast<void**>(sizing.GetAddressOf()));
        if (SUCCEEDED(hr))
            hr = factory->get_CornerRadiusProperty(reinterpret_cast<void**>(corner.GetAddressOf()));
    } else if (SUCCEEDED(hr) && SUCCEEDED(Query(element, abi::IGridId, grid))) {
        ComPtr<abi::GridStatics> factory;
        hr = Factory(L"Microsoft.UI.Xaml.Controls.Grid", abi::GridStaticsId,
                     reinterpret_cast<void**>(factory.GetAddressOf()));
        if (SUCCEEDED(hr))
            hr = factory->get_BorderBrushProperty(reinterpret_cast<void**>(stroke.GetAddressOf()));
        if (SUCCEEDED(hr))
            hr = factory->get_CornerRadiusProperty(reinterpret_cast<void**>(corner.GetAddressOf()));
    }
    if (SUCCEEDED(hr) && stroke)
        hr = state->properties[0].Save(element, stroke.Get(), unset.Get(), L"BorderBrush");
    if (SUCCEEDED(hr) && sizing)
        hr = state->properties[1].Save(element, sizing.Get(), unset.Get(), L"BackgroundSizing");
    if (SUCCEEDED(hr) && corner)
        hr = state->properties[2].Save(element, corner.Get(), unset.Get(), L"CornerRadius");
    if (SUCCEEDED(hr) && stroke) {
        ComPtr<IInspectable> brush;
        auto value = reinterpret_cast<void**>(brush.GetAddressOf());
        hr = border ? border->get_BorderBrush(value) : grid->get_BorderBrush(value);
        if (SUCCEEDED(hr) && brush) {
            hr = border ? border->put_BorderBrush(nullptr) : grid->put_BorderBrush(nullptr);
            state->properties[0].applied = SUCCEEDED(hr);
        }
    }
    if (SUCCEEDED(hr) && sizing) {
        hr = border->put_BackgroundSizing(1);
        state->properties[1].applied = SUCCEEDED(hr);
    }
    if (SUCCEEDED(hr) && corner) {
        abi::CornerRadius value{radius, radius, radius, radius};
        hr = border ? border->put_CornerRadius(value) : grid->put_CornerRadius(value);
        state->properties[2].applied = SUCCEEDED(hr);
    }
    if (SUCCEEDED(hr))
        m_state = std::move(state);
    return hr;
}

void SurfaceFrame::Restore() {
    m_state.reset();
}
}
