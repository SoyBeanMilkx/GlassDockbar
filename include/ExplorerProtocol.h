#pragma once

#include <windows.h>

namespace glass::explorer {
inline constexpr wchar_t ModuleName[] = L"glassExplorer.dll";
enum Command : WPARAM {
    Disable,
    Enable,
    Frames,
    CpuMicros,
    Captures,
    Repaints,
    Updates,
    Inspect,
    FirstFrameMicros,
    SubmitMicros,
    PresentMicros,
    GeometryUpdates,
    BufferResizes,
    BackdropResizes,
    ProfileStart,
    ProfileStop
};
inline constexpr wchar_t WindowProperty[] = L"GlassDockbar.Explorer.v46";
inline UINT ControlMessage() {
    return RegisterWindowMessageW(L"GlassDockbar.Explorer.Control.v46");
}
inline constexpr UINT FrameMessage = WM_APP + 0x6b1;
inline constexpr CLSID TapClsid = {
    0xb91556c0, 0x8e14, 0x4a83, {0x94, 0xcb, 0xca, 0x26, 0xbe, 0x4a, 0x19, 0x2c}};
}
