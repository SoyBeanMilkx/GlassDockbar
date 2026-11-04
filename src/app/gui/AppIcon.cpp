#include "AppIcon.h"
#include "Resources.h"
#include <algorithm>

namespace glass::gui {

AppIcon::~AppIcon() {
    for (const auto& [size, icon] : m_icons)
        if (icon)
            DestroyIcon(icon);
}

HICON AppIcon::Load(int size) const {
    auto [entry, added] = m_icons.try_emplace(size, nullptr);
    if (added)
        entry->second = static_cast<HICON>(
            LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, size, size, 0));
    return entry->second;
}

void AppIcon::Attach(HWND window, UINT dpi) const {
    SendMessageW(window, WM_SETICON, ICON_SMALL,
                 reinterpret_cast<LPARAM>(Load(GetSystemMetricsForDpi(SM_CXSMICON, dpi))));
    SendMessageW(window, WM_SETICON, ICON_BIG,
                 reinterpret_cast<LPARAM>(Load(GetSystemMetricsForDpi(SM_CXICON, dpi))));
}

void AppIcon::Draw(HDC dc, RECT bounds) const {
    int size = std::min(bounds.right - bounds.left, bounds.bottom - bounds.top);
    if (size > 0)
        if (auto icon = Load(size))
            DrawIconEx(dc, bounds.left, bounds.top, icon, size, size, 0, nullptr, DI_NORMAL);
}

}
