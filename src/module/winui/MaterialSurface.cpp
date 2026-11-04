#include "MaterialSurface.h"
#include "CompositionBrush.h"
#include "DrawingSurface.h"
#include "material/Appearance.h"
#include <algorithm>

namespace glass::winui {
namespace {
constexpr IID BrushId{0x483924e7, 0x99a5, 0x5377, {0x96, 0x8b, 0xde, 0xc6, 0xd4, 0x0b, 0xbc, 0xcd}};
}

MaterialSurface::~MaterialSurface() {
    Stop();
}

HRESULT MaterialSurface::Placement(material::win32::SurfacePlacement& placement) {
    HWND host = nullptr;
    abi::Rect bounds{};
    HRESULT hr = Geometry(m_geometry.Get(), host, bounds);
    if (hr != S_OK)
        return hr;
    placement = {
        host,
        bounds.x,
        bounds.y,
        bounds.width,
        bounds.height,
        std::min({material::CornerRadius(SurfaceCorner::Menu), bounds.width / 2.0, bounds.height / 2.0})};
    placement.matchDisplayRate = true;
    // Keep the antialiased fringe inside the native rounded clip.
    placement.edgeInset = 1.5f;
    placement.edgeSoftness = 2;
    m_host = host;
    return S_OK;
}

HRESULT MaterialSurface::Start(IInspectable* target, IInspectable* geometry,
                               const material::GlassStyle& style, std::function<void()> changed,
                               IInspectable* backdropTarget) {
    Stop();
    m_element = target;
    m_geometry = geometry;
    m_backdropTarget = backdropTarget;
    m_style = style;
    material::win32::SurfacePlacement placement;
    HRESULT hr = Placement(placement);
    if (hr != S_OK) {
        Stop();
        return hr;
    }
    hr =
        Factory(L"Microsoft.UI.Xaml.Hosting.ElementCompositionPreview",
                abi::IElementCompositionPreviewStaticsId, reinterpret_cast<void**>(m_preview.GetAddressOf()));
    ComPtr<abi::IUIElement> ui;
    if (SUCCEEDED(hr))
        hr = Query(target, abi::IUIElementId, ui);
    ComPtr<IInspectable> parent;
    if (SUCCEEDED(hr))
        hr = m_preview->GetElementVisual(ui.Get(), reinterpret_cast<void**>(parent.GetAddressOf()));
    ComPtr<abi::ICompositionObject> object;
    if (SUCCEEDED(hr))
        hr = Query(parent.Get(), abi::ICompositionObjectId, object);
    ComPtr<abi::ICompositor> compositor;
    if (SUCCEEDED(hr))
        hr = object->get_Compositor(reinterpret_cast<void**>(compositor.GetAddressOf()));
    auto output = std::make_shared<DrawingSurface>(compositor.Get());
    if (SUCCEEDED(hr))
        hr = m_live.Start(
            placement, style,
            [changed = std::move(changed)](HRESULT) {
                if (changed)
                    changed();
            },
            output);
    ComPtr<IInspectable> brush;
    ComPtr<abi::ICompositionSurfaceBrush> surfaceBrush;
    if (SUCCEEDED(hr))
        hr = compositor->CreateSurfaceBrushWithSurface(output->Surface(),
                                                       reinterpret_cast<void**>(surfaceBrush.GetAddressOf()));
    if (SUCCEEDED(hr))
        hr = Query(surfaceBrush.Get(), BrushId, brush);
    if (SUCCEEDED(hr)) {
        if (FAILED(Query(target, abi::IBorderId, m_border)))
            hr = Query(target, abi::IPanelId, m_panel);
    }
    if (SUCCEEDED(hr))
        hr = CreateCompositionBrush(brush.Get(), m_brush.GetAddressOf());
    if (FAILED(hr))
        Stop();
    return hr;
}

HRESULT MaterialSurface::Update() {
    if (!m_brush)
        return S_FALSE;
    material::win32::SurfacePlacement placement;
    HRESULT hr = Placement(placement);
    if (hr != S_OK)
        return hr;
    hr = m_live.Update(placement, m_style);
    if (FAILED(hr) || m_live.Status() != S_OK)
        return FAILED(hr) ? hr : m_live.Status();
    hr = m_frame.Apply(m_geometry.Get());
    if (SUCCEEDED(hr) && m_border)
        hr = m_backdrop.Apply(m_backdropTarget.Get());
    if (SUCCEEDED(hr) && m_panel) {
        ComPtr<abi::IUIElement> ui;
        ComPtr<IInspectable> placementVisual;
        hr = Query(m_element.Get(), abi::IUIElementId, ui);
        if (SUCCEEDED(hr))
            hr = m_preview->GetElementChildVisual(ui.Get(),
                                                  reinterpret_cast<void**>(placementVisual.GetAddressOf()));
        if (SUCCEEDED(hr))
            hr = m_backdrop.ApplyPlacement(placementVisual.Get());
    }
    if (FAILED(hr))
        return hr;
    ComPtr<IInspectable> current;
    auto value = reinterpret_cast<void**>(current.GetAddressOf());
    hr = m_border ? m_border->get_Background(value) : m_panel->get_Background(value);
    if (SUCCEEDED(hr) && current != m_brush) {
        m_original = current;
        hr = m_border ? m_border->put_Background(m_brush.Get()) : m_panel->put_Background(m_brush.Get());
    }
    return hr;
}

void MaterialSurface::Stop() {
    if ((m_border || m_panel) && m_brush) {
        ComPtr<IInspectable> current;
        auto value = reinterpret_cast<void**>(current.GetAddressOf());
        auto hr = m_border ? m_border->get_Background(value) : m_panel->get_Background(value);
        if (SUCCEEDED(hr) && current == m_brush) {
            if (m_border)
                m_border->put_Background(m_original.Get());
            else
                m_panel->put_Background(m_original.Get());
        }
    }
    m_live.Stop();
    m_frame.Restore();
    m_backdrop.Restore();
    m_original.Reset();
    m_brush.Reset();
    m_border.Reset();
    m_panel.Reset();
    m_preview.Reset();
    m_geometry.Reset();
    m_backdropTarget.Reset();
    m_element.Reset();
}
}
