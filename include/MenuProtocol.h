#pragma once
#include <windows.h>

namespace glass::menu {
inline constexpr wchar_t WindowProperty[] = L"GlassDockbar.ContextMenus.v3";
inline constexpr UINT RefreshMessage = WM_APP + 0x6b2;
inline UINT ControlMessage() {
    return RegisterWindowMessageW(L"GlassDockbar.ContextMenus.Control.v3");
}
}
