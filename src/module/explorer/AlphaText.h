#pragma once
#include <windows.h>

namespace glass::explorer {
BOOL DrawAlphaText(decltype(&ExtTextOutW) draw, HDC dc, int x, int y, UINT options, const RECT* clip,
                   LPCWSTR text, UINT count, const INT* spacing);
}
