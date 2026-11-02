#pragma once

#include <memory>
#include <vector>
#include <windows.h>

namespace glass {

class TaskbarPosition {
public:
    ~TaskbarPosition();
    HRESULT Apply(double lift);
    HRESULT Restore();

private:
    struct Window {
        HWND handle;
        int offset = 0;
        bool restoring = false;
        bool positioning = false;
    };
    static HRESULT Reposition(Window& state, int previousOffset);
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                       UINT_PTR subclass, DWORD_PTR data);
    std::vector<std::unique_ptr<Window>> m_windows;
};

}
