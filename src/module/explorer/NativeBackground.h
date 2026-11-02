#pragma once

#include <windows.h>

namespace glass::explorer {

HRESULT InstallNativeBackground();
HRESULT BindNativeBackground(HWND window, bool dark);
void UnbindNativeBackground(HWND window);

}
