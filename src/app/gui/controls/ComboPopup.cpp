#include "ComboPopup.h"
#include "Control.h"
#include <cmath>
#include <dwmapi.h>
#include <string>
#include <vector>
#include <windowsx.h>

namespace glass::gui::controls {
struct ComboPopup::State {
    HWND field, popup = nullptr, root = nullptr, parent = nullptr;
    const SettingsTheme& theme;
    bool open = false, dirty = true, revealPending = false;
    int selected = -1, hot = -1, direction = 1;
    RECT target{};
    Transition reveal;
    PaintBuffer buffer;
    std::vector<std::wstring> labels;

    State(HWND field, const SettingsTheme& theme) : field(field), theme(theme) {}
    ~State() {
        Close(false);
        if (popup)
            DestroyWindow(popup);
    }
    int RowHeight() const {
        return theme.Scale(38);
    }
    int Inset() const {
        return theme.Scale(6);
    }
    void Notify(int code) const {
        SendMessageW(GetParent(field), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(field), code),
                     reinterpret_cast<LPARAM>(field));
    }
    void Highlight(int index) {
        if (hot == index)
            return;
        hot = index;
        SendMessageW(popup, WM_SETREDRAW, FALSE, 0);
        SendMessageW(popup, LB_SETCURSEL, hot, 0);
        SendMessageW(popup, WM_SETREDRAW, TRUE, 0);
        dirty = true;
        InvalidateRect(popup, nullptr, FALSE);
    }
    void Close(bool commit) {
        if (!open)
            return;
        open = false;
        revealPending = false;
        theme.Frames().Stop(popup);
        ShowWindow(popup, SW_HIDE);
        for (HWND window : {root, parent})
            if (IsWindow(window))
                RemoveWindowSubclass(window, Owner, reinterpret_cast<UINT_PTR>(this));
        if (GetCapture() == field)
            ReleaseCapture();
        if (commit && hot >= 0 && hot < static_cast<int>(labels.size())) {
            SendMessageW(field, CB_SETCURSEL, hot, 0);
            Notify(CBN_SELENDOK);
            if (hot != selected)
                Notify(CBN_SELCHANGE);
        } else {
            Notify(CBN_SELENDCANCEL);
        }
        Notify(CBN_CLOSEUP);
        SendMessageW(field, ComboPopupChanged, 0, 0);
    }
    void Open() {
        if (open || !IsWindowEnabled(field))
            return;
        labels.clear();
        int count = static_cast<int>(SendMessageW(field, CB_GETCOUNT, 0, 0));
        for (int i = 0; i < count; ++i) {
            int size = static_cast<int>(SendMessageW(field, CB_GETLBTEXTLEN, i, 0));
            if (size < 0)
                return;
            std::wstring label(size + 1, L'\0');
            SendMessageW(field, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(label.data()));
            label.resize(size);
            labels.push_back(std::move(label));
        }
        if (labels.empty())
            return;
        if (!popup) {
            popup = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, L"LISTBOX", L"",
                                    WS_POPUP | LBS_HASSTRINGS | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT, 0,
                                    0, 0, 0, field, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!popup)
                return;
            SetWindowSubclass(popup, Procedure, 1, reinterpret_cast<DWORD_PTR>(this));
            const DWORD rounded = 2;
            const COLORREF border = theme.Colors().Border;
            DwmSetWindowAttribute(popup, 33, &rounded, sizeof(rounded));
            DwmSetWindowAttribute(popup, 34, &border, sizeof(border));
        }
        SendMessageW(popup, WM_SETFONT, reinterpret_cast<WPARAM>(theme.Typeface()), FALSE);
        SendMessageW(popup, LB_SETITEMHEIGHT, 0, RowHeight());
        SendMessageW(popup, LB_RESETCONTENT, 0, 0);
        for (const auto& label : labels)
            SendMessageW(popup, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        selected = static_cast<int>(SendMessageW(field, CB_GETCURSEL, 0, 0));
        hot = selected;
        SendMessageW(popup, LB_SETCURSEL, hot, 0);
        RECT bounds{};
        GetWindowRect(field, &bounds);
        MONITORINFO monitor{sizeof(monitor), {}, {}, 0};
        GetMonitorInfoW(MonitorFromWindow(field, MONITOR_DEFAULTTONEAREST), &monitor);
        int height = count * RowHeight() + 2 * Inset();
        int width = bounds.right - bounds.left;
        int y = bounds.bottom + theme.Scale(6);
        direction = y + height <= monitor.rcWork.bottom ? 1 : -1;
        if (direction < 0)
            y = bounds.top - theme.Scale(6) - height;
        y = std::clamp<LONG>(y, monitor.rcWork.top,
                             std::max(monitor.rcWork.top, monitor.rcWork.bottom - height));
        int x = std::clamp<LONG>(bounds.left, monitor.rcWork.left,
                                 std::max(monitor.rcWork.left, monitor.rcWork.right - width));
        target = {x, y, x + width, y + height};
        root = GetAncestor(field, GA_ROOT);
        parent = GetParent(field);
        for (HWND window : {root, parent})
            SetWindowSubclass(window, Owner, reinterpret_cast<UINT_PTR>(this),
                              reinterpret_cast<DWORD_PTR>(this));
        BOOL animations = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
        reveal.To(0, FrameClock::Now(), 0);
        open = true;
        dirty = true;
        SetWindowPos(popup, HWND_TOP, x, y - direction * theme.Scale(8), width, height, SWP_NOACTIVATE);
        SetLayeredWindowAttributes(popup, 0, 0, LWA_ALPHA);
        // Populate the entire backing image before any pixels become visible.
        HDC dc = GetDC(popup);
        Paint(dc);
        ReleaseDC(popup, dc);
        SetFocus(field);
        ShowWindow(popup, SW_SHOWNOACTIVATE);
        RedrawWindow(popup, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE);
        SetCapture(field);
        Notify(CBN_DROPDOWN);
        SendMessageW(field, ComboPopupChanged, 0, 0);
        if (!open)
            return;
        if (animations) {
            revealPending = true;
            theme.Frames().Start(popup, Frame);
        } else {
            reveal.To(1, FrameClock::Now(), 0);
            Frame(popup, FrameClock::Now());
        }
    }
    int Hit(LPARAM position) const {
        POINT point{GET_X_LPARAM(position), GET_Y_LPARAM(position)};
        ClientToScreen(field, &point);
        ScreenToClient(popup, &point);
        RECT bounds{};
        GetClientRect(popup, &bounds);
        if (point.x < Inset() || point.x >= bounds.right - Inset() || point.y < Inset())
            return -1;
        int index = (point.y - Inset()) / RowHeight();
        return index < static_cast<int>(labels.size()) ? index : -1;
    }
    void Paint(HDC dc) {
        RECT bounds{};
        GetClientRect(popup, &bounds);
        HDC canvas = buffer.Ensure(dc, bounds.right, bounds.bottom);
        if (!canvas)
            return;
        if (dirty) {
            FillRect(canvas, &bounds, theme.Brush());
            for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
                RECT row{Inset(), Inset() + i * RowHeight(), bounds.right - Inset(),
                         Inset() + (i + 1) * RowHeight()};
                if (i == hot || i == selected) {
                    RECT tile = row;
                    InflateRect(&tile, 0, -theme.Scale(2));
                    auto color = i == selected ? theme.Colors().Selected : theme.Colors().Hover;
                    theme.Round(canvas, tile, theme.Scale(7), color, color);
                }
                row.left += theme.Scale(12);
                row.right -= theme.Scale(28);
                theme.Text(canvas, row, labels[i], theme.Colors().Text, Font::BodyLarge,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                if (i == selected) {
                    row.left = row.right;
                    row.right += theme.Scale(26);
                    theme.Text(canvas, row, L"✓", theme.Colors().Accent, Font::BodyLarge,
                               DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
            }
            dirty = false;
        }
        BitBlt(dc, 0, 0, bounds.right, bounds.bottom, canvas, 0, 0, SRCCOPY);
    }
    static bool Frame(HWND popup, double now) {
        DWORD_PTR data = 0;
        if (!GetWindowSubclass(popup, Procedure, 1, &data))
            return false;
        auto& self = *reinterpret_cast<State*>(data);
        if (!self.open)
            return false;
        if (self.revealPending) {
            self.revealPending = false;
            self.reveal.To(1, now, 160, true);
        }
        bool running = self.reveal.Advance(now);
        int offset = std::lround((1 - self.reveal.value) * self.theme.Scale(8)) * self.direction;
        SetWindowPos(popup, nullptr, self.target.left, self.target.top - offset, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        SetLayeredWindowAttributes(popup, 0, static_cast<BYTE>(std::lround(255 * self.reveal.value)),
                                   LWA_ALPHA);
        return running;
    }
    static LRESULT CALLBACK Owner(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                  DWORD_PTR data) {
        auto& self = *reinterpret_cast<State*>(data);
        bool moved = false;
        if (message == WM_WINDOWPOSCHANGING) {
            auto flags = reinterpret_cast<WINDOWPOS*>(lParam)->flags;
            moved = !(flags & SWP_NOMOVE) || !(flags & SWP_NOSIZE) || (flags & SWP_HIDEWINDOW);
        }
        if ((message == WM_ACTIVATEAPP && !wParam) || message == WM_ENTERSIZEMOVE ||
            message == WM_DPICHANGED || moved || message == WM_DESTROY)
            self.Close(false);
        if (message == WM_NCDESTROY)
            RemoveWindowSubclass(window, Owner, id);
        return DefSubclassProc(window, message, wParam, lParam);
    }
    static LRESULT CALLBACK Procedure(HWND popup, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                      DWORD_PTR data) {
        auto& self = *reinterpret_cast<State*>(data);
        if (message == WM_ERASEBKGND)
            return 1;
        if (message == WM_PAINT) {
            PAINTSTRUCT paint{};
            self.Paint(BeginPaint(popup, &paint));
            EndPaint(popup, &paint);
            return 0;
        }
        if (message == WM_PRINT || message == WM_PRINTCLIENT) {
            self.Paint(reinterpret_cast<HDC>(wParam));
            return 0;
        }
        if (message == WM_MOUSEACTIVATE)
            return MA_NOACTIVATE;
        if (message == WM_NCDESTROY) {
            self.theme.Frames().Stop(popup);
            RemoveWindowSubclass(popup, Procedure, id);
            self.popup = nullptr;
        }
        return DefSubclassProc(popup, message, wParam, lParam);
    }
};

ComboPopup::ComboPopup(HWND field, const SettingsTheme& theme)
    : m_state(std::make_unique<State>(field, theme)) {}
ComboPopup::~ComboPopup() = default;
bool ComboPopup::IsOpen() const {
    return m_state->open;
}
bool ComboPopup::Handle(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result) {
    auto& s = *m_state;
    if (message == CB_GETDROPPEDSTATE) {
        result = s.open;
        return true;
    }
    if (message == CB_GETCOMBOBOXINFO) {
        result = DefSubclassProc(s.field, message, wParam, lParam);
        if (result && s.popup)
            reinterpret_cast<COMBOBOXINFO*>(lParam)->hwndList = s.popup;
        return true;
    }
    if (message == CB_SHOWDROPDOWN) {
        wParam ? s.Open() : s.Close(false);
        return true;
    }
    if (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK) {
        if (!s.open)
            s.Open();
        else if (s.Hit(lParam) < 0)
            s.Close(false);
        return true;
    }
    if (message == WM_MOUSEMOVE && s.open) {
        s.Highlight(s.Hit(lParam));
        return true;
    }
    if (message == WM_LBUTTONUP && s.open) {
        int hit = s.Hit(lParam);
        if (hit >= 0) {
            s.Highlight(hit);
            s.Close(true);
        }
        return true;
    }
    if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) {
        if (wParam == VK_ESCAPE && s.open) {
            s.Close(false);
            return true;
        }
        if (wParam == VK_TAB)
            s.Close(false);
        if (wParam == VK_F4 || wParam == VK_SPACE || wParam == VK_RETURN ||
            (message == WM_SYSKEYDOWN && (wParam == VK_UP || wParam == VK_DOWN))) {
            s.open ? s.Close(wParam != VK_F4) : s.Open();
            return true;
        }
        if (wParam == VK_UP || wParam == VK_DOWN || wParam == VK_HOME || wParam == VK_END) {
            if (!s.open)
                s.Open();
            else
                s.Highlight(wParam == VK_HOME  ? 0
                            : wParam == VK_END ? int(s.labels.size()) - 1
                                               : std::clamp(s.hot + (wParam == VK_DOWN ? 1 : -1), 0,
                                                            int(s.labels.size()) - 1));
            return true;
        }
    }
    if (message == WM_CHAR && (wParam == L' ' || wParam == L'\r' || wParam == 27))
        return true;
    if (message == WM_CHAR && s.open && wParam >= 32) {
        wchar_t prefix[]{static_cast<wchar_t>(wParam), 0};
        int index =
            static_cast<int>(SendMessageW(s.popup, LB_FINDSTRING, s.hot, reinterpret_cast<LPARAM>(prefix)));
        if (index != LB_ERR)
            s.Highlight(index);
        return true;
    }
    if (s.open && (message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN || message == CB_SETCURSEL)) {
        s.Close(false);
        return message != CB_SETCURSEL;
    }
    if (message == WM_MOUSEWHEEL) {
        if (s.open)
            s.Close(false);
        SendMessageW(GetParent(s.field), message, wParam, lParam);
        return true;
    }
    if (message == WM_KILLFOCUS || message == WM_CANCELMODE || message == WM_CAPTURECHANGED ||
        (message == WM_SHOWWINDOW && !wParam) || message == WM_SETFONT || message == WM_ENABLE ||
        message == WM_THEMECHANGED)
        s.Close(false);
    return false;
}
}
