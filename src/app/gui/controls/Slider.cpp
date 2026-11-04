#include "Control.h"
#include <objidl.h>

#include <cmath>
#include <gdiplus.h>
#include <windowsx.h>

namespace glass::gui::controls {
namespace {
class Slider final : public Control {
public:
    using Control::Control;

private:
    bool m_dragging = false;
    int m_grabOffset = 0;
    RECT Channel() const {
        RECT channel{};
        SendMessageW(window, TBM_GETCHANNELRECT, 0, reinterpret_cast<LPARAM>(&channel));
        int inset =
            std::min(theme.Scale(7), static_cast<int>(std::max(0L, channel.right - channel.left - 2) / 2));
        channel.left += inset;
        channel.right -= inset;
        return channel;
    }
    void Track(int x) {
        RECT channel = Channel();
        int minimum = static_cast<int>(SendMessageW(window, TBM_GETRANGEMIN, 0, 0));
        int maximum = static_cast<int>(SendMessageW(window, TBM_GETRANGEMAX, 0, 0));
        double amount = std::clamp(double(x - m_grabOffset - channel.left) /
                                       std::max<LONG>(1, channel.right - channel.left - 1),
                                   0.0, 1.0);
        int value = minimum + static_cast<int>(std::lround(amount * (maximum - minimum)));
        if (value == SendMessageW(window, TBM_GETPOS, 0, 0))
            return;
        SendMessageW(window, TBM_SETPOS, FALSE, value);
        SendMessageW(GetParent(window), WM_HSCROLL, MAKEWPARAM(TB_THUMBTRACK, value),
                     reinterpret_cast<LPARAM>(window));
        Repaint();
        // Keep paint delivery alive for the whole drag, after press feedback ends.
        // Multiple input samples share one frame instead of starving WM_PAINT.
        RequestFrame();
    }
    void EndDrag() {
        if (!m_dragging)
            return;
        m_dragging = false;
        if (GetCapture() == window)
            ReleaseCapture();
        Changed(WM_LBUTTONUP);
        SendMessageW(GetParent(window), WM_HSCROLL,
                     MAKEWPARAM(TB_THUMBPOSITION, SendMessageW(window, TBM_GETPOS, 0, 0)),
                     reinterpret_cast<LPARAM>(window));
        SendMessageW(GetParent(window), WM_HSCROLL, TB_ENDTRACK, reinterpret_cast<LPARAM>(window));
    }
    bool Message(UINT message, WPARAM wParam, LPARAM lParam, LRESULT&) override {
        if (message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL) {
            // A wheel scrolls the settings page, even when a slider has focus.
            // Never let the native trackbar turn scrolling into a parameter edit.
            SendMessageW(GetParent(window), message, wParam, lParam);
            return true;
        }
        if (message == WM_KEYDOWN &&
            (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN ||
             wParam == VK_PRIOR || wParam == VK_NEXT || wParam == VK_HOME || wParam == VK_END))
            return true;
        if ((message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK) && IsWindowEnabled(window)) {
            RECT channel = Channel();
            int center =
                channel.left + static_cast<int>((channel.right - channel.left - 1) * motion[2].value);
            int offset = GET_X_LPARAM(lParam) - center;
            m_grabOffset = std::abs(offset) <= theme.Scale(9) &&
                                   std::abs(GET_Y_LPARAM(lParam) - Bounds().bottom / 2) <= theme.Scale(12)
                               ? offset
                               : 0;
            SetFocus(window);
            m_dragging = true;
            SetCapture(window);
            Track(GET_X_LPARAM(lParam));
            Changed(message);
            return true;
        }
        if (message == WM_MOUSEMOVE && m_dragging) {
            Track(GET_X_LPARAM(lParam));
            return true;
        }
        if (message == WM_LBUTTONUP && m_dragging) {
            Track(GET_X_LPARAM(lParam));
            EndDrag();
            return true;
        }
        if (message == WM_CAPTURECHANGED || message == WM_CANCELMODE || (message == WM_ENABLE && !wParam))
            EndDrag();
        return false;
    }
    void Changed(UINT) override {
        bool dragging = m_dragging;
        Animate(1, dragging ? 1.f : 0.f, 110);
        int minimum = static_cast<int>(SendMessageW(window, TBM_GETRANGEMIN, 0, 0));
        int maximum = static_cast<int>(SendMessageW(window, TBM_GETRANGEMAX, 0, 0));
        int value = static_cast<int>(SendMessageW(window, TBM_GETPOS, 0, 0));
        float position = maximum > minimum ? float(value - minimum) / (maximum - minimum) : 0.f;
        // Position always matches input; only hover/press feedback is animated.
        Animate(2, position, 0);
    }
    void Paint(HDC dc) const override {
        RECT area = Bounds(), channel = Channel();
        int y = area.bottom / 2;
        int center = channel.left + static_cast<int>((channel.right - channel.left - 1) * motion[2].value);
        bool enabled = IsWindowEnabled(window);
        bool focused =
            GetFocus() == window && !(SendMessageW(window, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);
        auto accent = enabled ? Mix(theme.Colors().Accent, theme.Colors().OnSelected,
                                    motion[0].value * .06f + motion[1].value * .18f)
                              : theme.Colors().Disabled;
        auto track = enabled ? Mix(theme.Colors().Track, theme.Colors().Selected, motion[0].value * .35f)
                             : theme.Colors().DisabledContainer;
        float dpi = theme.Scale(96) / 96.f;
        Gdiplus::Graphics graphics(dc);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        auto color = [](COLORREF value) {
            return Gdiplus::Color(255, GetRValue(value), GetGValue(value), GetBValue(value));
        };
        Gdiplus::Pen rail(color(track), 14 * dpi);
        rail.SetStartCap(Gdiplus::LineCapRound);
        rail.SetEndCap(Gdiplus::LineCapRound);
        graphics.DrawLine(&rail, float(channel.left), float(y), float(channel.right - 1), float(y));
        rail.SetColor(color(accent));
        if (center > channel.left)
            graphics.DrawLine(&rail, float(channel.left), float(y), float(center), float(y));
        else {
            Gdiplus::SolidBrush fill(color(accent));
            graphics.FillEllipse(&fill, center - 7 * dpi, y - 7 * dpi, 14 * dpi, 14 * dpi);
        }
        float width = (focused ? 5 : 3 + motion[0].value * .75f + motion[1].value * 1.25f) * dpi;
        float half = ((focused ? 10 : 8) * dpi - width) / 2;
        Gdiplus::Pen marker(color(enabled ? theme.Colors().OnAccent : theme.Colors().Field), width);
        marker.SetStartCap(Gdiplus::LineCapRound);
        marker.SetEndCap(Gdiplus::LineCapRound);
        graphics.DrawLine(&marker, float(center), y - half, float(center), y + half);
    }
};
}
void AttachSlider(HWND window, const SettingsTheme& theme) {
    new Slider(window, theme);
}
}
