#pragma once
#include <windows.h>

namespace glass::menu::modern {
HRESULT Start(HWND desktop, HMODULE module);
void Stop();
void Opening(HWND desktop, HMODULE module, HWND window);
bool Dispatch(UINT message, WPARAM argument);
}
