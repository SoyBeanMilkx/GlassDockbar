#pragma once
#include <windows.h>

namespace glass::material::win32 {

class SurfaceVisibility {
public:
    bool Covered(HWND host, const RECT& bounds, bool sceneChanged);

private:
    HWND m_host = nullptr;
    RECT m_bounds{};
    bool m_covered = false;
};

}
