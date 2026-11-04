#include "ColorSpectrum.h"
#include "Control.h"
#include <cmath>
#include <vector>
#include <windowsx.h>

namespace glass::gui::controls {
Hsv Hsv::FromColor(COLORREF color) {
    float r = GetRValue(color) / 255.f, g = GetGValue(color) / 255.f, b = GetBValue(color) / 255.f;
    float top = std::max({r, g, b}), bottom = std::min({r, g, b}), span = top - bottom;
    float hue = !span ? 0 : top == r ? (g - b) / span : top == g ? (b - r) / span + 2 : (r - g) / span + 4;
    return {std::fmod(hue / 6 + 1, 1.f), top ? span / top : 0, top};
}

COLORREF Hsv::Color() const {
    float h = (hue - std::floor(hue)) * 6;
    float chroma = value * saturation, x = chroma * (1 - std::abs(std::fmod(h, 2.f) - 1)), m = value - chroma;
    float r = h < 1 || h >= 5 ? chroma : h < 2 || h >= 4 ? x : 0;
    float g = h >= 1 && h < 3 ? chroma : h < 1 || h < 4 ? x : 0;
    float b = h >= 3 && h < 5 ? chroma : h >= 2 && h < 6 ? x : 0;
    return RGB(std::lround((r + m) * 255), std::lround((g + m) * 255), std::lround((b + m) * 255));
}

namespace {
class ColorSpectrum final : public Control {
public:
    ColorSpectrum(HWND window, const SettingsTheme& theme, bool hue)
        : Control(window, theme, true, false), m_hue(hue) {}
    Hsv color;
    void Set(Hsv value) {
        color = value;
        Repaint();
    }

private:
    bool m_hue, m_dragging = false;
    mutable float m_cachedHue = -1;
    mutable int m_width = 0, m_height = 0;
    mutable std::vector<DWORD> m_pixels;
    RECT Area() const {
        RECT area = Bounds();
        InflateRect(&area, -theme.Scale(8), -theme.Scale(8));
        return area;
    }
    void Notify() {
        Repaint();
        SendMessageW(GetParent(window), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(window), BN_CLICKED),
                     reinterpret_cast<LPARAM>(window));
    }
    void Track(LPARAM point) {
        auto area = Area();
        float x = std::clamp(
            float(GET_X_LPARAM(point) - area.left) / std::max(1L, area.right - area.left - 1), 0.f, 1.f);
        if (m_hue)
            color.hue = x;
        else {
            color.saturation = x;
            color.value = 1 - std::clamp(float(GET_Y_LPARAM(point) - area.top) /
                                             std::max(1L, area.bottom - area.top - 1),
                                         0.f, 1.f);
        }
        Notify();
    }
    bool Message(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result) override {
        switch (message) {
        case WM_GETDLGCODE:
            result = DLGC_WANTARROWS;
            return true;
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL:
            return true;
        case WM_LBUTTONDOWN:
            SetFocus(window);
            SetCapture(window);
            m_dragging = true;
            Track(lParam);
            return true;
        case WM_MOUSEMOVE:
            if (m_dragging)
                Track(lParam);
            return true;
        case WM_LBUTTONUP:
            if (m_dragging) {
                Track(lParam);
                m_dragging = false;
                ReleaseCapture();
            }
            return true;
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
            m_dragging = false;
            return true;
        case WM_KEYDOWN:
            if (wParam < VK_LEFT || wParam > VK_DOWN)
                return false;
            if (m_hue)
                color.hue = std::clamp(color.hue + (wParam == VK_LEFT || wParam == VK_DOWN ? -1 : 1) / 360.f,
                                       0.f, 1.f);
            else if (wParam == VK_LEFT || wParam == VK_RIGHT)
                color.saturation =
                    std::clamp(color.saturation + (wParam == VK_LEFT ? -.01f : .01f), 0.f, 1.f);
            else
                color.value = std::clamp(color.value + (wParam == VK_DOWN ? -.01f : .01f), 0.f, 1.f);
            Notify();
            return true;
        }
        return false;
    }
    void Paint(HDC dc) const override {
        auto bounds = Bounds(), area = Area();
        int width = area.right - area.left, height = area.bottom - area.top;
        SetDCBrushColor(dc, theme.Colors().Dialog);
        FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        if (width <= 0 || height <= 0)
            return;
        if (width != m_width || height != m_height || (!m_hue && color.hue != m_cachedHue)) {
            m_width = width;
            m_height = height;
            m_cachedHue = color.hue;
            m_pixels.resize(width * height);
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x) {
                    Hsv sample = m_hue ? Hsv{float(x) / std::max(1, width - 1), 1, 1}
                                       : Hsv{color.hue, float(x) / std::max(1, width - 1),
                                             1 - float(y) / std::max(1, height - 1)};
                    auto rgb = sample.Color();
                    m_pixels[y * width + x] = (GetRValue(rgb) << 16) | (GetGValue(rgb) << 8) | GetBValue(rgb);
                }
        }
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        SetDIBitsToDevice(dc, area.left, area.top, width, height, 0, 0, 0, height, m_pixels.data(), &info,
                          DIB_RGB_COLORS);
        theme.MaskCorners(dc, area, m_hue ? height / 2 : theme.Scale(12), theme.Colors().Dialog);
        int x = area.left + std::lround((width - 1) * (m_hue ? color.hue : color.saturation));
        int y =
            m_hue ? (area.top + area.bottom) / 2 : area.top + std::lround((height - 1) * (1 - color.value));
        int radius = theme.Scale(7);
        RECT indicator{x - radius, y - radius, x + radius + 1, y + radius + 1};
        theme.Round(dc, indicator, radius, theme.Colors().Card, theme.Colors().Outline);
        InflateRect(&indicator, -theme.Scale(3), -theme.Scale(3));
        auto fill = m_hue ? Hsv{color.hue, 1, 1}.Color() : color.Color();
        theme.Round(dc, indicator, radius, fill, fill);
        Focus(dc);
    }
};
}
void AttachColorSpectrum(HWND window, const SettingsTheme& theme, bool hue) {
    new ColorSpectrum(window, theme, hue);
}
void SetSpectrumColor(HWND window, Hsv color) {
    if (auto* spectrum = dynamic_cast<ColorSpectrum*>(Control::Find(window)))
        spectrum->Set(color);
}
Hsv SpectrumColor(HWND window) {
    auto* spectrum = dynamic_cast<ColorSpectrum*>(Control::Find(window));
    return spectrum ? spectrum->color : Hsv{};
}
}
