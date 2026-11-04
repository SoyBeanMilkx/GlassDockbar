#pragma once
#include <windows.h>

namespace glass::gui::controls {
inline HWND FindChild(HWND window, int id) {
    struct Search {
        int id;
        HWND result = nullptr;
    } search{id};
    EnumChildWindows(
        window,
        [](HWND child, LPARAM data) -> BOOL {
            auto& search = *reinterpret_cast<Search*>(data);
            if (GetDlgCtrlID(child) != search.id)
                return TRUE;
            search.result = child;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.result;
}
} // namespace glass::gui::controls
