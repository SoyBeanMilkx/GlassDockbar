#pragma once

#include "LiveSurface.h"
#include "material/d3d11/Texture.h"
#include <dcomp.h>

namespace glass::material::win32 {

class WindowSurface {
public:
    ~WindowSurface();
    HRESULT Start(const SurfacePlacement& placement, const GlassStyle& style, std::function<void()> changed);
    HRESULT Update(const SurfacePlacement& placement, const GlassStyle& style);
    void Show(bool visible);
    void Stop();
    HRESULT Status() const {
        return m_live.Status();
    }
    LiveSurface::Statistics Stats() const {
        return m_live.Stats();
    }

private:
    void Position();
    HWND m_window = nullptr, m_backdrop = nullptr;
    SurfacePlacement m_placement;
    RECT m_canvas{}, m_clip{};
    LiveSurface m_live;
    d3d11::ComPtr<IDCompositionDevice> m_compositor;
    d3d11::ComPtr<IDCompositionTarget> m_target;
    d3d11::ComPtr<IDCompositionVisual> m_visual;
    bool m_visible = false;
};

}
