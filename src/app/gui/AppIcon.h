#pragma once
#include <map>
#include <windows.h>

namespace glass::gui {

class AppIcon {
public:
    AppIcon() = default;
    ~AppIcon();
    AppIcon(const AppIcon&) = delete;
    AppIcon& operator=(const AppIcon&) = delete;
    void Attach(HWND window, UINT dpi) const;
    void Draw(HDC dc, RECT bounds) const;

private:
    HICON Load(int size) const;
    mutable std::map<int, HICON> m_icons;
};

}
