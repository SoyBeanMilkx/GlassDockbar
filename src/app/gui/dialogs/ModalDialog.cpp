#include "ModalDialog.h"
#include "Resources.h"
#include "controls/Controls.h"
#include <algorithm>
#include <dwmapi.h>
#include <stdexcept>
#include <windowsx.h>

namespace glass::gui {
INT_PTR ModalDialog::Run(HWND owner, const wchar_t* title, int width, int height) {
    m_owner = owner;
    m_title = title;
    m_width = width;
    m_height = height;
    auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_SURFACE), owner, Procedure,
                                  reinterpret_cast<LPARAM>(this));
    if (m_error)
        std::rethrow_exception(m_error);
    if (result == -1)
        throw std::runtime_error("Cannot create settings dialog");
    return result;
}

HWND ModalDialog::Add(const wchar_t* type, const wchar_t* text, int id, DWORD style) {
    HWND control = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 0, 0,
                                   window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   GetModuleHandleW(nullptr), nullptr);
    if (!control)
        throw std::runtime_error("Cannot create dialog control");
    theme.Attach(control, Font::BodyMedium);
    return control;
}

void ModalDialog::Button(const wchar_t* text, int id, bool primary) {
    auto control = Add(L"BUTTON", text, id, primary ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON);
    controls::AttachActionButton(control, theme,
                                 primary ? controls::ButtonStyle::Filled : controls::ButtonStyle::Text, true);
    if (primary)
        SendMessageW(window, DM_SETDEFID, id, 0);
}

RECT ModalDialog::Rect(int x, int y, int width, int height) const {
    return {theme.Scale(x), theme.Scale(y), theme.Scale(x + width), theme.Scale(y + height)};
}

RECT ModalDialog::Bounds() const {
    RECT area{};
    GetClientRect(window, &area);
    return area;
}

void ModalDialog::Place(int id, RECT area) {
    SetWindowPos(GetDlgItem(window, id), nullptr, area.left, area.top, area.right - area.left,
                 area.bottom - area.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

void ModalDialog::Command(int id, int) {
    if (id == IDOK || id == IDCANCEL)
        EndDialog(window, id);
}

void ModalDialog::Initialize(HWND handle) {
    window = handle;
    theme.Apply(SettingsTheme::Of(m_owner));
    theme.Bind(window);
    SetWindowTextW(window, m_title);
    theme.SetDpi(GetDpiForWindow(m_owner ? m_owner : window));
    BOOL dark = FALSE;
    DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
    DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    COLORREF border = DWMWA_COLOR_NONE;
    DwmSetWindowAttribute(window, DWMWA_BORDER_COLOR, &border, sizeof(border));
    MARGINS margins{};
    DwmExtendFrameIntoClientArea(window, &margins);
    EnableMenuItem(GetSystemMenu(window, FALSE), SC_SIZE, MF_BYCOMMAND | MF_GRAYED);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(m_owner, MONITOR_DEFAULTTONEAREST), &monitor);
    RECT owner = monitor.rcWork;
    if (m_owner)
        GetWindowRect(m_owner, &owner);
    int width = std::min(theme.Scale(m_width), static_cast<int>(monitor.rcWork.right - monitor.rcWork.left));
    int height =
        std::min(theme.Scale(m_height), static_cast<int>(monitor.rcWork.bottom - monitor.rcWork.top));
    int x =
        std::clamp((owner.left + owner.right - width) / 2, monitor.rcWork.left, monitor.rcWork.right - width);
    int y = std::clamp((owner.top + owner.bottom - height) / 2, monitor.rcWork.top,
                       monitor.rcWork.bottom - height);
    SetWindowPos(window, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    Create();
    m_ready = true;
    Layout();
}

void ModalDialog::Render(HDC dc) {
    auto area = Bounds();
    auto buffer = m_buffer.Ensure(dc, area.right, area.bottom);
    if (!buffer)
        return;
    SetDCBrushColor(buffer, theme.Colors().Dialog);
    FillRect(buffer, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    Paint(buffer);
    BitBlt(dc, 0, 0, area.right, area.bottom, buffer, 0, 0, SRCCOPY);
}

INT_PTR CALLBACK ModalDialog::Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) noexcept {
    auto* self = reinterpret_cast<ModalDialog*>(GetWindowLongPtrW(window, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            self = reinterpret_cast<ModalDialog*>(lParam);
            SetWindowLongPtrW(window, DWLP_USER, lParam);
            self->Initialize(window);
            return TRUE;
        }
        if (message == WM_NCCALCSIZE) {
            SetWindowLongPtrW(window, DWLP_MSGRESULT, 0);
            return TRUE;
        }
        if (!self || !self->m_ready)
            return FALSE;
        if (self->Message(message, wParam, lParam))
            return TRUE;
        switch (message) {
        case WM_NCPAINT:
            return TRUE;
        case WM_NCACTIVATE:
            SetWindowLongPtrW(window, DWLP_MSGRESULT, DefWindowProcW(window, message, wParam, -1));
            return TRUE;
        case WM_SYSCOMMAND:
            if ((wParam & 0xfff0) == SC_SIZE || (wParam & 0xfff0) == SC_MAXIMIZE)
                return TRUE;
            return FALSE;
        case WM_THEMECHANGED:
            self->theme.Apply(SettingsTheme::Of(GetWindow(window, GW_OWNER)));
            self->theme.Refresh(window);
            return TRUE;
        case WM_NCHITTEST: {
            POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(window, &point);
            SetWindowLongPtrW(window, DWLP_MSGRESULT, point.y < self->theme.Scale(76) ? HTCAPTION : HTCLIENT);
            return TRUE;
        }
        case WM_SIZE:
            self->Layout();
            return TRUE;
        case WM_DPICHANGED: {
            self->theme.SetDpi(HIWORD(wParam));
            for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
                self->theme.Attach(child, Font::BodyMedium);
            auto area = *reinterpret_cast<RECT*>(lParam);
            SetWindowPos(window, nullptr, area.left, area.top, area.right - area.left, area.bottom - area.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            self->Layout();
            InvalidateRect(window, nullptr, FALSE);
            return TRUE;
        }
        case WM_ERASEBKGND:
            return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            self->Render(BeginPaint(window, &paint));
            EndPaint(window, &paint);
            return TRUE;
        }
        case WM_PRINTCLIENT:
            self->Render(reinterpret_cast<HDC>(wParam));
            return TRUE;
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT: {
            auto dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, self->theme.Colors().Text);
            SetBkColor(dc, self->theme.Colors().Card);
            return reinterpret_cast<INT_PTR>(self->theme.Brush());
        }
        case WM_NOTIFY:
            if (controls::PaintNotification(reinterpret_cast<NMHDR*>(lParam))) {
                SetWindowLongPtrW(window, DWLP_MSGRESULT, CDRF_SKIPDEFAULT);
                return TRUE;
            }
            return FALSE;
        case WM_COMMAND:
            self->Command(LOWORD(wParam), HIWORD(wParam));
            return TRUE;
        case WM_CLOSE:
            EndDialog(window, IDCANCEL);
            return TRUE;
        }
    } catch (...) {
        if (self)
            self->m_error = std::current_exception();
        EndDialog(window, IDCANCEL);
    }
    return FALSE;
}
}
