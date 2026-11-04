#include "SettingsTheme.h"
#include "controls/Controls.h"

#include <objidl.h>

#include <algorithm>
#include <gdiplus.h>
#include <stdexcept>
#include <uxtheme.h>

namespace glass::gui {
namespace {

// MD3 baseline tokens (size/weight/line-height/tracking), with Windows system font families.
// https://github.com/material-components/material-web/blob/main/tokens/versions/v0_192/_md-sys-typescale.scss
// Baselines come from font metrics; Chinese uses real available weights, never synthetic bold.
constexpr TextStyle Fonts[]{{L"Segoe UI", 16, 400, 24, 0, .5f},  // body-large
                            {L"Segoe UI", 14, 400, 20, 0, .25f}, // body-medium
                            {L"Segoe UI", 12, 400, 16, 0, .4f},  // body-small
                            {L"Segoe UI", 14, 500, 20, 0, .1f},  // label-large
                            {L"Segoe UI", 12, 500, 16, 0, .5f},  // label-medium
                            {L"Segoe UI", 16, 500, 24, 0, .15f}, // title-medium
                            {L"Segoe UI", 22, 400, 28, 0, 0},    // title-large
                            {L"Segoe UI", 24, 400, 32, 0, 0}};   // headline-small
static_assert(std::size(Fonts) == static_cast<size_t>(Font::Count));

Gdiplus::Color Color(COLORREF color) {
    return {255, GetRValue(color), GetGValue(color), GetBValue(color)};
}

}

SettingsTheme::SettingsTheme() {
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&m_graphics, &input, nullptr) != Gdiplus::Ok)
        throw std::runtime_error("Cannot initialize settings graphics");
    m_card = CreateSolidBrush(m_palette.Card);
    m_field = CreateSolidBrush(m_palette.Field);
    SetDpi(96);
}

SettingsTheme::~SettingsTheme() {
    for (auto font : m_fonts)
        DeleteObject(font);
    DeleteObject(m_card);
    DeleteObject(m_field);
    Gdiplus::GdiplusShutdown(m_graphics);
}

bool SettingsTheme::Apply(const ThemePalette& palette) {
    if (m_palette == palette)
        return false;
    m_palette = palette;
    DeleteObject(m_card);
    DeleteObject(m_field);
    m_card = CreateSolidBrush(m_palette.Card);
    m_field = CreateSolidBrush(m_palette.Field);
    return true;
}

void SettingsTheme::Bind(HWND window) {
    SetPropW(window, L"GlassDockbar.Theme", this);
}

ThemePalette SettingsTheme::Of(HWND window) {
    auto* theme = static_cast<SettingsTheme*>(GetPropW(window, L"GlassDockbar.Theme"));
    return theme ? theme->Colors() : ThemePalette{};
}

void SettingsTheme::Refresh(HWND window) const {
    EnumChildWindows(
        window,
        [](HWND child, LPARAM) -> BOOL {
            SendMessageW(child, WM_THEMECHANGED, 0, 0);
            controls::InvalidateScrollPanel(child);
            return TRUE;
        },
        0);
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void SettingsTheme::SetDpi(UINT dpi) {
    m_text.Reset();
    m_dpi = dpi ? dpi : 96;
    for (size_t i = 0; i < m_fonts.size(); ++i) {
        DeleteObject(m_fonts[i]);
        const auto& font = Fonts[i];
        m_fonts[i] = CreateFontW(-Scale(static_cast<int>(font.size)), 0, 0, 0, font.weight, FALSE, FALSE,
                                 FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 ANTIALIASED_QUALITY, DEFAULT_PITCH, font.family);
    }
}

int SettingsTheme::Scale(int value) const {
    return MulDiv(value, m_dpi, 96);
}

HFONT SettingsTheme::Typeface(Font font) const {
    return m_fonts[static_cast<size_t>(font)];
}

Font SettingsTheme::FontRole(HFONT font) const {
    auto found = std::find(m_fonts.begin(), m_fonts.end(), font);
    return found == m_fonts.end() ? Font::BodyLarge : static_cast<Font>(found - m_fonts.begin());
}

TextStyle SettingsTheme::TypeStyle(Font font) {
    return Fonts[static_cast<size_t>(font)];
}

HBRUSH SettingsTheme::Brush(bool field) const {
    return field ? m_field : m_card;
}

int SettingsTheme::TextHeight(HDC dc, int width, std::wstring_view text, Font font) const {
    return m_text.MeasureHeight(dc, width, text, TypeStyle(font), m_dpi / 96.f);
}

void SettingsTheme::Text(HDC dc, RECT area, std::wstring_view text, COLORREF color, Font font,
                         UINT alignment) const {
    if (color == CLR_INVALID)
        color = m_palette.Text;
    const auto& style = Fonts[static_cast<size_t>(font)];
    if (m_text.Draw(dc, area, text, style, m_dpi / 96.f, color, alignment))
        return;
    auto previous = SelectObject(dc, Typeface(font));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, text.data(), static_cast<int>(text.size()), &area, alignment | DT_NOPREFIX);
    SelectObject(dc, previous);
}

void SettingsTheme::Round(HDC dc, RECT area, int radius, COLORREF fill, COLORREF border) {
    if (area.right <= area.left || area.bottom <= area.top)
        return;
    Gdiplus::Graphics graphics(dc);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    // Match the half-pixel stroke coordinates below. With GDI+'s default pixel
    // origin, the bottom/right antialiasing spills beyond the HWND and is clipped.
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    Gdiplus::GraphicsPath shape;
    float x = static_cast<float>(area.left) + 0.5f, y = static_cast<float>(area.top) + 0.5f;
    float w = static_cast<float>(area.right - area.left) - 1,
          h = static_cast<float>(area.bottom - area.top) - 1;
    float diameter = static_cast<float>(std::max(1, std::min(radius * 2, static_cast<int>(std::min(w, h)))));
    shape.AddArc(x, y, diameter, diameter, 180, 90);
    shape.AddArc(x + w - diameter, y, diameter, diameter, 270, 90);
    shape.AddArc(x + w - diameter, y + h - diameter, diameter, diameter, 0, 90);
    shape.AddArc(x, y + h - diameter, diameter, diameter, 90, 90);
    shape.CloseFigure();
    Gdiplus::SolidBrush brush(Color(fill));
    graphics.FillPath(&brush, &shape);
    if (border != fill) {
        Gdiplus::Pen pen(Color(border));
        graphics.DrawPath(&pen, &shape);
    }
}

void SettingsTheme::MaskCorners(HDC dc, RECT area, int radius, COLORREF outside) {
    float x = static_cast<float>(area.left), y = static_cast<float>(area.top);
    float w = static_cast<float>(area.right - area.left), h = static_cast<float>(area.bottom - area.top);
    float d = std::min(static_cast<float>(radius * 2), std::min(w, h));
    if (d <= 0)
        return;
    Gdiplus::Graphics graphics(dc);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::GraphicsPath mask(Gdiplus::FillModeAlternate);
    mask.AddRectangle(Gdiplus::RectF(x - 1, y - 1, w + 2, h + 2));
    mask.AddArc(x, y, d, d, 180, 90);
    mask.AddArc(x + w - d, y, d, d, 270, 90);
    mask.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    mask.AddArc(x, y + h - d, d, d, 90, 90);
    mask.CloseFigure();
    Gdiplus::SolidBrush brush(Color(outside));
    graphics.FillPath(&brush, &mask);
}

void SettingsTheme::Attach(HWND control, Font font) const {
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(Typeface(font)), FALSE);
    SetWindowTheme(control, L"Explorer", nullptr);
}

}
