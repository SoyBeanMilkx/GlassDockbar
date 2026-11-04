#pragma once
#include <windows.h>

namespace glass::gui::controls {
inline constexpr UINT FocusChanged = WM_APP + 0x55;
inline constexpr UINT Shortcut = WM_APP + 0x56;
} // namespace glass::gui::controls
