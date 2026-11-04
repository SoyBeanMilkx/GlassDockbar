#pragma once
#include "TextRenderer.h"
#include "ThemePalette.h"
#include "controls/FrameClock.h"
#include <windows.h>

#include <array>
#include <commctrl.h>
#include <string_view>

namespace glass::gui {

enum class Font {
    BodyLarge,
    BodyMedium,
    BodySmall,
    LabelLarge,
    LabelMedium,
    TitleMedium,
    TitleLarge,
    HeadlineSmall,
    Count
};

class SettingsTheme {
public:
    SettingsTheme();
    ~SettingsTheme();
    SettingsTheme(const SettingsTheme&) = delete;
    SettingsTheme& operator=(const SettingsTheme&) = delete;
    void SetDpi(UINT dpi);
    bool Apply(const ThemePalette& palette);
    const ThemePalette& Colors() const {
        return m_palette;
    }
    void Bind(HWND window);
    void Refresh(HWND window) const;
    static ThemePalette Of(HWND window);
    int Scale(int value) const;
    HFONT Typeface(Font font = Font::BodyLarge) const;
    Font FontRole(HFONT font) const;
    static TextStyle TypeStyle(Font font);
    int TextHeight(HDC dc, int width, std::wstring_view text, Font font = Font::BodyMedium) const;
    HBRUSH Brush(bool field = false) const;
    void Text(HDC dc, RECT area, std::wstring_view text, COLORREF color = CLR_INVALID,
              Font font = Font::BodyLarge, UINT alignment = DT_LEFT | DT_VCENTER | DT_SINGLELINE) const;
    static void Round(HDC dc, RECT area, int radius, COLORREF fill, COLORREF border);
    static void MaskCorners(HDC dc, RECT area, int radius, COLORREF outside);
    void Attach(HWND control, Font font = Font::BodyLarge) const;
    controls::FrameClock& Frames() const {
        return m_frames;
    }

private:
    mutable TextRenderer m_text;
    ThemePalette m_palette;
    mutable controls::FrameClock m_frames;
    ULONG_PTR m_graphics = 0;
    UINT m_dpi = 96;
    std::array<HFONT, static_cast<size_t>(Font::Count)> m_fonts{};
    HBRUSH m_card = nullptr, m_field = nullptr;
};

}
