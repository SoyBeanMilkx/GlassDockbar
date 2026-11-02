#pragma once

#include <unordered_map>
#include <windows.h>

namespace glass::window {

class MaximizedLayout {
public:
    void Apply(HWND window, const RECT& work);
    void Forget(HWND window);

private:
    struct Target {
        RECT work;
        HMONITOR monitor;
        DWORD thread;
        UINT dpi;
    };
    std::unordered_map<HWND, Target> m_targets;
};

}
