#pragma once

#include <windows.h>

namespace glass::explorer {
bool PaintScrollBar(HDC dc, int part, int state, const RECT& rect, UINT dpi, bool dark);
}
