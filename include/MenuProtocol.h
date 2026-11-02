#pragma once
#include <windows.h>

namespace glass::menu {
inline constexpr wchar_t WindowProperty[] = L"GlassDockbar.ContextMenus.v1";
inline constexpr UINT RefreshMessage = WM_APP + 0x6b2;
inline UINT ControlMessage() {
    return RegisterWindowMessageW(L"GlassDockbar.ContextMenus.Control.v1");
}
inline constexpr CLSID TapClsid{0x85f78139, 0xd26b, 0x46e1, {0xb4, 0x35, 0x9f, 0x02, 0x6a, 0x58, 0x22, 0x74}};
}
