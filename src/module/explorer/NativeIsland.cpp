#include "NativeIsland.h"
#include "UiMetrics.h"
#include <commctrl.h>
#include <cwchar>
#include <dwmapi.h>
#include <iterator>

namespace glass::explorer {
namespace {
constexpr wchar_t IslandProperty[] = L"GlassDockbar.Explorer.Island.v44";
void Clear(HWND window, bool transparent = true) {
    UiTiming timing(UiWork::IslandPaint);
    RECT rect{};
    GetClientRect(window, &rect);
    HDC dc = GetDCEx(window, nullptr, DCX_CACHE);
    if (dc) {
        HBRUSH brush = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        if (!transparent) {
            BOOL dark = FALSE;
            DwmGetWindowAttribute(GetAncestor(window, GA_ROOT), 20, &dark, sizeof(dark));
            brush = CreateSolidBrush(dark ? RGB(32, 32, 32) : GetSysColor(COLOR_WINDOW));
        }
        FillRect(dc, &rect, brush);
        if (!transparent)
            DeleteObject(brush);
        ReleaseDC(window, dc);
    }
}

LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    if (message == WM_NCDESTROY) {
        RemovePropW(window, IslandProperty);
        RemoveWindowSubclass(window, Procedure, id);
    }
    if (message == WM_ERASEBKGND) {
        Clear(window);
        return 1;
    }
    LRESULT result = DefSubclassProc(window, message, wParam, lParam);
    if (message == WM_PAINT || message == WM_SIZE)
        Clear(window);
    return result;
}
}

void ConfigureNativeIslands(HWND window, bool enabled) {
    EnumChildWindows(
        window,
        [](HWND child, LPARAM value) -> BOOL {
            wchar_t type[64]{};
            GetClassNameW(child, type, std::size(type));
            if (wcscmp(type, L"FileExplorer_FolderViewIsland"))
                return TRUE;
            auto id = reinterpret_cast<UINT_PTR>(&Procedure);
            bool attached = GetPropW(child, IslandProperty) != nullptr;
            if (value && !attached && SetWindowSubclass(child, Procedure, id, 0)) {
                if (SetPropW(child, IslandProperty, reinterpret_cast<HANDLE>(1)))
                    Clear(child);
                else
                    RemoveWindowSubclass(child, Procedure, id);
            }
            if (!value && attached) {
                RemoveWindowSubclass(child, Procedure, id);
                RemovePropW(child, IslandProperty);
                Clear(child, false);
                InvalidateRect(child, nullptr, TRUE);
            }
            return TRUE;
        },
        enabled);
}
}
