#pragma once
#include <windows.h>

namespace glass::explorer {
HRESULT ConfigureWindow(HWND window, bool enabled);
bool IsExplorerWindow(HWND window);
}
