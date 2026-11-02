#define ____FIReference_1_boolean_INTERFACE_DEFINED__
#include "BackdropOverride.h"
#include "utils/Logging.h"
#include <windows.ui.composition.h>

namespace glass::winui {
namespace composition = ABI::Windows::UI::Composition;
namespace abi {
constexpr IID BackdropTargetId{0x397dafe4, 0xb6c2, 0x5bb9, {0x95, 0x1d, 0xf5, 0x70, 0x7d, 0xe8, 0xb7, 0xbc}};
struct BackdropTarget : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_SystemBackdrop(composition::ICompositionBrush**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_SystemBackdrop(composition::ICompositionBrush*) = 0;
};
}
struct BackdropOverride::State {
    ComPtr<abi::BackdropTarget> target;
    ComPtr<composition::ICompositionBrush> original, replacement;
    ComPtr<abi::IVisual> placement;
    float opacity = 1;
    bool hidden = false;

    ~State() {
        float currentOpacity = 0;
        if (hidden && SUCCEEDED(placement->get_Opacity(&currentOpacity)) && currentOpacity == 0)
            placement->put_Opacity(opacity);
        ComPtr<composition::ICompositionBrush> current;
        if (replacement && SUCCEEDED(target->get_SystemBackdrop(current.GetAddressOf())) &&
            current == replacement) {
            auto hr = target->put_SystemBackdrop(original.Get());
            if (FAILED(hr))
                Log(L"Cannot restore native popup backdrop", hr);
        }
    }
};

BackdropOverride::BackdropOverride() = default;
BackdropOverride::~BackdropOverride() = default;

HRESULT BackdropOverride::Apply(IInspectable* element) {
    if (!element) {
        Restore();
        return S_OK;
    }
    ComPtr<abi::BackdropTarget> target;
    auto hr = Query(element, abi::BackdropTargetId, target);
    if (FAILED(hr))
        return hr;
    if (!m_state || m_state->target != target) {
        Restore();
        m_state = std::make_unique<State>();
        m_state->target = target;
    }
    ComPtr<composition::ICompositionBrush> current;
    hr = target->get_SystemBackdrop(current.GetAddressOf());
    if (FAILED(hr) || current == m_state->replacement || !current)
        return hr;
    ComPtr<composition::ICompositionObject> object;
    ComPtr<composition::ICompositor> compositor;
    ComPtr<composition::ICompositionColorBrush> color;
    ComPtr<composition::ICompositionBrush> transparent;
    hr = current.As(&object);
    if (SUCCEEDED(hr))
        hr = object->get_Compositor(compositor.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = compositor->CreateColorBrushWithColor({0, 0, 0, 0}, color.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = color.As(&transparent);
    // Keep the native backdrop link and its controller registration alive.
    if (SUCCEEDED(hr))
        hr = target->put_SystemBackdrop(transparent.Get());
    if (SUCCEEDED(hr)) {
        m_state->original = current;
        m_state->replacement = transparent;
        Log(L"Native popup backdrop replaced with transparent brush");
    }
    return hr;
}

HRESULT BackdropOverride::ApplyPlacement(IInspectable* visual) {
    if (!visual) {
        Restore();
        return S_OK;
    }
    ComPtr<abi::IVisual> placement;
    auto hr = Query(visual, abi::IVisualId, placement);
    if (FAILED(hr))
        return hr;
    if (!m_state || m_state->placement != placement) {
        Restore();
        m_state = std::make_unique<State>();
        m_state->placement = placement;
    }
    float opacity = 0;
    hr = placement->get_Opacity(&opacity);
    if (FAILED(hr) || (m_state->hidden && opacity == 0))
        return hr;
    // Preserve the external backdrop link and let XAML own its geometry and lifetime.
    hr = placement->put_Opacity(0);
    if (SUCCEEDED(hr)) {
        m_state->opacity = opacity;
        m_state->hidden = true;
    }
    return hr;
}

void BackdropOverride::Restore() {
    m_state.reset();
}
}
