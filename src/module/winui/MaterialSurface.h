#pragma once
#include "BackdropOverride.h"
#include "Element.h"
#include "SurfaceFrame.h"
#include "material/win32/LiveSurface.h"

namespace glass::winui {
class MaterialSurface {
public:
    ~MaterialSurface();
    HRESULT Start(IInspectable* target, IInspectable* geometry, const material::GlassStyle& style,
                  std::function<void()> changed, IInspectable* backdropTarget = nullptr);
    HRESULT Update();
    void Stop();
    HWND Window() const {
        return m_host;
    }

private:
    HRESULT Placement(material::win32::SurfacePlacement& placement);
    material::win32::LiveSurface m_live;
    material::GlassStyle m_style;
    SurfaceFrame m_frame;
    BackdropOverride m_backdrop;
    ComPtr<IInspectable> m_element, m_geometry, m_backdropTarget;
    ComPtr<abi::IElementCompositionPreviewStatics> m_preview;
    ComPtr<IInspectable> m_original;
    ComPtr<abi::IBorder> m_border;
    ComPtr<abi::IPanel> m_panel;
    ComPtr<IInspectable> m_brush;
    HWND m_host = nullptr;
};
}
