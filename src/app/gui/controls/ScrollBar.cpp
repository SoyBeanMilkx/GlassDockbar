#include "Control.h"
#include <cmath>
#include <windowsx.h>

namespace glass::gui::controls {
namespace {
class ScrollBar final : public Control {
public:
    using Control::Control;

private:
    bool m_dragging = false;
    int m_grab = 0, m_position = 0;
    SCROLLINFO Info() const {
        SCROLLINFO info{sizeof(info), SIF_ALL, 0, 0, 0, 0, 0};
        GetScrollInfo(window, SB_CTL, &info);
        return info;
    }
    RECT Thumb() const {
        auto info = Info();
        int track = std::max(1L, Bounds().bottom - theme.Scale(8));
        int length = std::clamp(MulDiv(track, info.nPage, std::max(1, info.nMax - info.nMin + 1)),
                                std::min(track, theme.Scale(32)), track);
        int range = std::max(1, info.nMax - info.nMin - static_cast<int>(info.nPage) + 1);
        int top = theme.Scale(4) + MulDiv(track - length, info.nPos - info.nMin, range);
        int width = theme.Scale(4) + std::lround(theme.Scale(3) * std::max(motion[0].value, motion[1].value));
        int left = (Bounds().right - width) / 2;
        return {left, top, left + width, top + length};
    }
    void Track(int y) {
        auto info = Info();
        auto thumb = Thumb();
        int travel = Bounds().bottom - theme.Scale(8) - (thumb.bottom - thumb.top);
        int range = std::max(0, info.nMax - info.nMin - static_cast<int>(info.nPage) + 1);
        m_position =
            info.nMin +
            std::lround(std::clamp(double(y - m_grab - theme.Scale(4)) / std::max(1, travel), 0., 1.) *
                        range);
        SendMessageW(GetParent(window), WM_VSCROLL, MAKEWPARAM(SB_THUMBTRACK, m_position),
                     reinterpret_cast<LPARAM>(window));
        Repaint();
        RequestFrame();
    }
    void EndDrag() {
        if (!m_dragging)
            return;
        m_dragging = false;
        if (GetCapture() == window)
            ReleaseCapture();
        Animate(1, 0, 120);
        SendMessageW(GetParent(window), WM_VSCROLL, SB_ENDSCROLL, reinterpret_cast<LPARAM>(window));
    }
    bool Message(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result) override {
        if (message == SBM_GETSCROLLINFO) {
            result = DefSubclassProc(window, message, wParam, lParam);
            auto* info = reinterpret_cast<SCROLLINFO*>(lParam);
            if (result && m_dragging && (info->fMask & SIF_TRACKPOS))
                info->nTrackPos = m_position;
            return true;
        }
        if (message == SBM_SETSCROLLINFO || message == SBM_SETPOS || message == SBM_SETRANGE ||
            message == SBM_SETRANGEREDRAW) {
            result = DefSubclassProc(window, message == SBM_SETRANGEREDRAW ? SBM_SETRANGE : message,
                                     message == SBM_SETSCROLLINFO ? FALSE : wParam,
                                     message == SBM_SETPOS ? FALSE : lParam);
            Repaint();
            return true;
        }
        if (message == WM_MOUSEWHEEL) {
            SendMessageW(GetParent(window), message, wParam, lParam);
            return true;
        }
        if (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK) {
            auto thumb = Thumb();
            int y = GET_Y_LPARAM(lParam);
            m_grab = y >= thumb.top && y < thumb.bottom ? y - thumb.top : (thumb.bottom - thumb.top) / 2;
            m_position = Info().nPos;
            m_dragging = true;
            SetCapture(window);
            Animate(1, 1, 100);
            Track(y);
            return true;
        }
        if (message == WM_MOUSEMOVE && m_dragging) {
            Track(GET_Y_LPARAM(lParam));
            return true;
        }
        if (message == WM_LBUTTONUP && m_dragging) {
            Track(GET_Y_LPARAM(lParam));
            EndDrag();
            return true;
        }
        if (message == WM_CAPTURECHANGED || message == WM_CANCELMODE || (message == WM_SHOWWINDOW && !wParam))
            EndDrag();
        return false;
    }
    void Paint(HDC dc) const override {
        auto area = Bounds();
        SetDCBrushColor(dc, theme.Colors().Background);
        FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        auto thumb = Thumb();
        auto color =
            Mix(theme.Colors().Border, theme.Colors().Outline, std::max(motion[0].value, motion[1].value));
        theme.Round(dc, thumb, (thumb.right - thumb.left) / 2, color, color);
    }
};
}
void AttachScrollBar(HWND window, const SettingsTheme& theme) {
    new ScrollBar(window, theme);
}
}
