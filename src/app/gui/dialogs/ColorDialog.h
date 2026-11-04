#pragma once
#include <optional>
#include <windows.h>

namespace glass::gui {
std::optional<COLORREF> PickColor(HWND owner, COLORREF initial);
}
