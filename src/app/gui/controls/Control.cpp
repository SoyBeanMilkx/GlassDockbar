#include "Control.h"
#include "Events.h"
#include <stdexcept>
#include <windowsx.h>

namespace glass::gui::controls {
namespace {
constexpr UINT_PTR Subclass = 0x474442;
}

COLORREF Mix(COLORREF from, COLORREF to, float amount) {
    amount = std::clamp(amount, 0.0f, 1.0f);
    auto blend = [amount](int a, int b) { return static_cast<BYTE>(a + (b - a) * amount + 0.5f); };
    return RGB(blend(GetRValue(from), GetRValue(to)), blend(GetGValue(from), GetGValue(to)),
               blend(GetBValue(from), GetBValue(to)));
}

Control::Control(HWND handle, const SettingsTheme& style, bool customPaint, bool pointerFeedback)
    : window(handle), theme(style), m_custom(customPaint), m_pointerFeedback(pointerFeedback) {
    if (!SetWindowSubclass(window, Procedure, Subclass, reinterpret_cast<DWORD_PTR>(this)))
        throw std::runtime_error("Cannot attach settings control");
}

Control* Control::Find(HWND window) {
    DWORD_PTR data = 0;
    GetWindowSubclass(window, Procedure, Subclass, &data);
    return reinterpret_cast<Control*>(data);
}

void Control::Animate(size_t channel, float target, unsigned duration, bool easeOut) {
    BOOL enabled = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0);
    if (!enabled || !(GetWindowLongPtrW(window, GWL_STYLE) & WS_VISIBLE))
        duration = 0;
    double now = FrameClock::Now();
    if (!motion[channel].To(target, now, duration, easeOut))
        return;
    if (Tick(now))
        theme.Frames().Start(window, Frame);
    else
        theme.Frames().Stop(window);
    Repaint();
}

bool Control::Frame(HWND window, double now) {
    auto* control = Find(window);
    if (!control)
        return false;
    bool active = control->Tick(now);
    control->Repaint();
    return active;
}

bool Control::Tick(double now) {
    bool active = false;
    for (auto& item : motion)
        active = item.Advance(now) || active;
    return OnFrame() || active;
}

void Control::Settle() {
    for (auto& item : motion)
        item.Finish();
    theme.Frames().Stop(window);
    m_dirty = true;
}

void Control::Repaint() {
    m_dirty = true;
    InvalidateRect(window, nullptr, FALSE);
}

void Control::RequestFrame() {
    theme.Frames().Start(window, Frame);
}

RECT Control::Bounds() const {
    RECT bounds{};
    GetClientRect(window, &bounds);
    return bounds;
}

void Control::Focus(HDC dc) const {
    if (GetFocus() != window || (SendMessageW(window, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
        return;
    RECT bounds = Bounds();
    InflateRect(&bounds, -theme.Scale(2), -theme.Scale(2));
    DrawFocusRect(dc, &bounds);
}

void Control::Render(HDC dc) const {
    RECT bounds = Bounds();
    if (bounds.right <= 0 || bounds.bottom <= 0)
        return;
    HDC buffer = m_buffer.Ensure(dc, bounds.right, bounds.bottom);
    if (!buffer)
        return;
    // Every frame includes the background; no dependency on parent erasure or native dirty bounds.
    if (m_dirty) {
        FillRect(buffer, &bounds, theme.Brush());
        Paint(buffer);
        m_dirty = false;
    }
    int saved = SaveDC(dc);
    IntersectClipRect(dc, 0, 0, bounds.right, bounds.bottom);
    BitBlt(dc, 0, 0, bounds.right, bounds.bottom, buffer, 0, 0, SRCCOPY);
    RestoreDC(dc, saved);
}

LRESULT CALLBACK Control::Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                    DWORD_PTR data) noexcept {
    auto* self = reinterpret_cast<Control*>(data);
    if (message == WM_NCDESTROY) {
        self->Settle();
        RemoveWindowSubclass(window, Procedure, id);
        delete self;
        return DefSubclassProc(window, message, wParam, lParam);
    }
    if (message == WM_KEYDOWN && wParam == 'S' && GetKeyState(VK_CONTROL) < 0) {
        PostMessageW(GetParent(window), Shortcut, MAKEWPARAM('S', MOD_CONTROL), 0);
        return 0;
    }
    if (message == WM_CHAR && wParam == 19)
        return 0;
    LRESULT handled = 0;
    if (self->Message(message, wParam, lParam, handled))
        return handled;
    if (message == WM_SHOWWINDOW && !wParam)
        self->Settle();
    if (self->m_custom && (message == WM_PAINT || message == WM_PRINTCLIENT || message == WM_PRINT)) {
        // Trackbars invalidate only their native thumb. Our animated thumb can be larger.
        if (message == WM_PAINT) {
            InvalidateRect(window, nullptr, FALSE);
            PAINTSTRUCT paint{};
            self->Render(BeginPaint(window, &paint));
            EndPaint(window, &paint);
        } else {
            self->Render(reinterpret_cast<HDC>(wParam));
        }
        return 0;
    }
    if (self->m_custom && message == WM_ERASEBKGND)
        return 1;
    if (message == WM_MOUSEMOVE && self->m_pointerFeedback) {
        POINT cursor{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        RECT bounds = self->Bounds();
        bool hot = PtInRect(&bounds, cursor) && IsWindowEnabled(window);
        if (hot != self->hot) {
            self->hot = hot;
            self->Animate(0, hot ? 1.f : 0.f, 120);
            TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, window, 0};
            TrackMouseEvent(&tracking);
        }
    }
    if (self->m_pointerFeedback && (message == WM_MOUSELEAVE || (message == WM_ENABLE && !wParam))) {
        self->hot = false;
        self->Animate(0, 0, 120);
    }
    LRESULT result = DefSubclassProc(window, message, wParam, lParam);
    switch (message) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_KEYDOWN:
    case WM_KEYUP:
    case BM_SETCHECK:
    case BM_SETSTATE:
    case BM_CLICK:
    case WM_CAPTURECHANGED:
    case WM_MOUSEMOVE:
    case WM_MOUSELEAVE:
    case TBM_SETPOS:
    case TBM_SETRANGE:
    case TBM_SETRANGEMIN:
    case TBM_SETRANGEMAX:
    case CB_SETCURSEL:
    case WM_COMMAND:
    case WM_ENABLE:
        self->Changed(message);
        if (message == WM_ENABLE)
            self->Repaint();
        break;
    case WM_SETFOCUS:
        PostMessageW(GetParent(window), FocusChanged, GetDlgCtrlID(window), 0);
        [[fallthrough]];
    case WM_KILLFOCUS:
        InvalidateScrollPanel(GetParent(window));
        [[fallthrough]];
    case WM_SIZE:
    case WM_SETFONT:
    case WM_SETTEXT:
    case WM_UPDATEUISTATE:
    case WM_THEMECHANGED:
        self->Repaint();
        break;
    }
    return result;
}

void AttachInput(HWND window, const SettingsTheme& theme) {
    new Control(window, theme, false);
}

void InvalidateControl(HWND window) {
    if (auto* control = Control::Find(window))
        control->Repaint();
    else
        InvalidateRect(window, nullptr, FALSE);
}

bool PaintNotification(const NMHDR* notification) {
    if (notification->code != NM_CUSTOMDRAW)
        return false;
    auto* control = Control::Find(notification->hwndFrom);
    auto& draw = *reinterpret_cast<const NMCUSTOMDRAW*>(notification);
    if (!control || !control->m_custom || draw.dwDrawStage != CDDS_PREPAINT)
        return false;
    // Native button state changes can draw directly, outside WM_PAINT. Keep that path custom too.
    control->Render(draw.hdc);
    control->Repaint();
    return true;
}

} // namespace glass::gui::controls
