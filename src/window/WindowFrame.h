#pragma once

#include <windows.h>

namespace glass::window {

struct FrameGeometry {
    RECT bounds{};
    double radius = 0;
};

class WindowFrame {
public:
    ~WindowFrame();
    WindowFrame() = default;
    WindowFrame(const WindowFrame&) = delete;
    WindowFrame& operator=(const WindowFrame&) = delete;
    HRESULT Attach(HWND window, double radius = 8);
    HRESULT Enable(bool enabled);
    HRESULT Geometry(FrameGeometry& geometry) const;
    void Reset();

private:
    HWND m_window = nullptr;
    DWORD m_border = 0, m_corners = 0;
    double m_radius = 8;
    bool m_enabled = false;
};

}
