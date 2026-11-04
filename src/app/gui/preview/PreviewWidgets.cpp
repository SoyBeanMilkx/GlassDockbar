#include "PreviewWidgets.h"
#include "controls/Control.h"
#include "GlassPreview.h"
#include <objidl.h>

#include <gdiplus.h>

namespace glass::gui::preview {
void DrawPreviewWidget(HDC dc, const SettingsTheme& theme, RECT area, PreviewWidget kind, float glass) {
    if (IsRectEmpty(&area) || kind == PreviewWidget::None)
        return;
    COLORREF ink = controls::Mix(theme.Colors().Muted, RGB(229, 239, 248), glass);
    COLORREF tile = controls::Mix(theme.Colors().Selected, RGB(215, 232, 247), glass);
    Gdiplus::Graphics graphics(dc);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.TranslateTransform(float(area.left), float(area.top));
    float width = 256, height = 160;
    if (kind == PreviewWidget::Window) {
        float scale = std::min(
            {theme.Scale(96) / 96.f, (area.right - area.left) / 320.f, (area.bottom - area.top) / 160.f});
        width = (area.right - area.left) / scale;
        height = (area.bottom - area.top) / scale;
        graphics.ScaleTransform(scale, scale);
    } else
        graphics.ScaleTransform(float(area.right - area.left) / width,
                                float(area.bottom - area.top) / height);
    auto pill = [&](float x, float y, float w, float h, COLORREF color, int alpha = 255) {
        Gdiplus::SolidBrush brush(
            Gdiplus::Color(alpha, GetRValue(color), GetGValue(color), GetBValue(color)));
        float d = std::min({10.f, w, h});
        Gdiplus::GraphicsPath path;
        path.AddArc(x, y, d, d, 180, 90);
        path.AddArc(x + w - d, y, d, d, 270, 90);
        path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        path.AddArc(x, y + h - d, d, d, 90, 90);
        path.CloseFigure();
        graphics.FillPath(&brush, &path);
    };
    auto grid = [&](int columns, int rows, float x, float y, float width, float height, float size) {
        for (int row = 0; row < rows; ++row)
            for (int col = 0; col < columns; ++col)
                pill(x + (col + .5f) * width / columns - size / 2, y + (row + .5f) * height / rows - size / 2,
                     size, size, row == 0 && col == 0 ? theme.Colors().Accent : ink, 170);
    };
    auto heading = [&] { pill(20, 17, 48, 5, ink, 180); };
    auto lines = [&](float x, float y, float w) {
        pill(x, y, w, 4, ink, 160);
        pill(x, y + 10, w * .67f, 3, ink, 100);
    };
    switch (kind) {
    case PreviewWidget::Explorer:
        heading();
        for (int i = 0; i < 3; ++i)
            pill(216 + i * 9, 18, 3, 3, ink, 140);
        pill(16, 34, 224, 14, tile, 65);
        pill(16, 56, 47, 88, tile, 70);
        for (int i = 0; i < 4; ++i)
            pill(25, 68 + i * 18, 26 - i % 2 * 7, 3, ink, 110);
        grid(3, 2, 76, 52, 166, 88, 21);
        break;
    case PreviewWidget::Menu:
        for (int i = 0; i < 5; ++i) {
            if (i == 1)
                pill(14, 39, 228, 23, tile, 100);
            pill(25, 20 + i * 26, 8, 8, ink, 170);
            pill(46, 22 + i * 26, 125 - i % 3 * 25, 4, ink, 145);
        }
        pill(216, 48, 5, 5, ink, 170);
        break;
    case PreviewWidget::Tray:
        grid(3, 3, 22, 16, 212, 128, 18);
        break;
    case PreviewWidget::Start:
        pill(24, 18, 208, 16, tile, 100);
        pill(37, 24, 7, 5, ink, 150);
        pill(53, 25, 78, 3, ink, 110);
        grid(5, 2, 22, 42, 212, 62, 13);
        lines(29, 116, 77);
        lines(143, 116, 77);
        pill(24, 145, 12, 4, ink, 150);
        pill(221, 145, 10, 4, ink, 150);
        break;
    case PreviewWidget::QuickSettings:
        for (int i = 0; i < 6; ++i) {
            float x = 18 + i % 3 * 76, y = 18 + i / 3 * 41;
            pill(x, y, 68, 30, i == 0 ? theme.Colors().Accent : tile, i == 0 ? 210 : 100);
            pill(x + 28, y + 12, 12, 5, i == 0 ? theme.Colors().OnAccent : ink, 165);
        }
        for (int i = 0; i < 2; ++i) {
            pill(23, 114 + i * 22, 8, 5, ink, 150);
            pill(43, 115 + i * 22, 190, 4, ink, 65);
            pill(43, 115 + i * 22, i ? 98 : 142, 4, ink, 175);
        }
        break;
    case PreviewWidget::Notification:
        heading();
        for (int i = 0; i < 2; ++i) {
            pill(18, 42 + i * 50, 220, 42, tile, 65);
            pill(28, 53 + i * 50, 12, 12, ink, 150);
            lines(51, 54 + i * 50, 152);
        }
        break;
    case PreviewWidget::Calendar:
        heading();
        grid(7, 5, 18, 41, 220, 102, 6);
        break;
    case PreviewWidget::Window: {
        pill(0, 0, width, 30, theme.Colors().Field, 190);
        pill(18, 13, 72, 4, ink, 85);
        for (int i = 0; i < 3; ++i)
            pill(width - 48 + i * 12, 13, 4, 4, ink, 90);
        pill(14, 44, 48, height - 58, theme.Colors().Field, 200);
        pill(24, 54, 28, 20, theme.Colors().Selected);
        for (int i = 0; i < 4; ++i)
            pill(34, 60 + i * 23, 8, 8, i ? ink : theme.Colors().Accent, i ? 65 : 150);
        pill(82, 50, 90, 5, ink, 110);
        pill(82, 65, 144, 3, ink, 45);
        float available = width - 98, left = (available - 12) * .62f;
        for (int i = 0; i < 2; ++i) {
            float x = i ? 82 + left + 12 : 82;
            float w = i ? available - left - 12 : left;
            pill(x, 86, w, height - 100, theme.Colors().Field, 170);
            pill(x + 14, 100, std::min(80.f, w - 28), 4, ink, 70);
            pill(x + 14, 116, (w - 28) * .8f, 3, ink, 35);
            pill(x + 14, 128, (w - 28) * .55f, 3, ink, 35);
        }
        break;
    }
    case PreviewWidget::None:
        break;
    }
}
} // namespace glass::gui::preview
