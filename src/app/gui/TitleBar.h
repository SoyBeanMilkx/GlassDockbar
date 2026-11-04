#pragma once
#include "AppIcon.h"
#include "theme/SettingsTheme.h"

namespace glass::gui {
class TitleBar {
public:
    static constexpr int Height = 32;
    TitleBar();
    ~TitleBar();
    void Attach(HWND window);
    void Paint(HDC dc, const SettingsTheme& theme, const AppIcon& icon, int sidebarWidth) const;

private:
    void Refresh() const;
    void PaintButtons(HDC dc, const SettingsTheme& theme) const;
    void ButtonState(int hover, bool pressed);
    static LRESULT CALLBACK Procedure(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    HWND m_window = nullptr;
    int m_hover = HTNOWHERE;
    bool m_pressed = false;
};
}
