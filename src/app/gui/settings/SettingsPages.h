#pragma once
#include "AppIcon.h"
#include "theme/SettingsTheme.h"
#include <GlassSettings.h>
#include <functional>

namespace glass::gui {
class SettingsPages {
public:
    using FindControl = std::function<HWND(int)>;
    using CreateControl = std::function<HWND(const wchar_t*, const wchar_t*, int, DWORD, int, Font)>;
    SettingsPages(const SettingsTheme& theme, const AppIcon& icon, FindControl find)
        : m_theme(theme), m_icon(icon), Find(std::move(find)) {}
    void Create(HWND content, HWND appearance, const CreateControl& create);
    void Layout(int page, int width);
    void Paint(HDC dc, int invalid, GlassComponent component) const;
    void PaintAppearance(HDC dc, int invalid) const;
    static int Height(int page);

private:
    int Scale(int value) const {
        return m_theme.Scale(value);
    }
    RECT Rect(int x, int y, int width, int height) const;
    void Place(int id, int x, int y, int width, int height);
    void Row(int id, int top, int height = 58);
    void Field(HDC dc, int id, int invalid) const;
    const SettingsTheme& m_theme;
    const AppIcon& m_icon;
    FindControl Find;
    HWND m_content = nullptr, m_appearancePanel = nullptr;
    int m_page = 0, m_width = 920;
};
} // namespace glass::gui
