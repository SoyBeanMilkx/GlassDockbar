#include "TitleBar.h"
#include <algorithm>
#include <dwmapi.h>
#include <uxtheme.h>
#include <windowsx.h>

namespace glass::gui {
namespace {
constexpr int Buttons[]{HTMINBUTTON, HTMAXBUTTON, HTCLOSE};

RECT ButtonArea(HWND window, int height) {
    RECT area{}, native{}, bounds{};
    GetClientRect(window, &area);
    area.left = area.right - MulDiv(138, GetDpiForWindow(window), 96);
    if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CAPTION_BUTTON_BOUNDS, &native, sizeof(native))) &&
        !IsRectEmpty(&native)) {
        POINT origin{};
        ClientToScreen(window, &origin);
        GetWindowRect(window, &bounds);
        area.left = native.left + bounds.left - origin.x;
        area.right = native.right + bounds.left - origin.x;
    }
    area.top = 0;
    area.bottom = height;
    return area;
}
}

TitleBar::TitleBar() {
    BufferedPaintInit();
}

TitleBar::~TitleBar() {
    if (m_window)
        RemoveWindowSubclass(m_window, Procedure, 0);
    BufferedPaintUnInit();
}

void TitleBar::Attach(HWND window) {
    m_window = window;
    SetWindowSubclass(window, Procedure, 0, reinterpret_cast<DWORD_PTR>(this));
    Refresh();
    SetWindowPos(window, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

void TitleBar::Refresh() const {
    if (!m_window)
        return;
    MARGINS margins{0, 0, MulDiv(Height, GetDpiForWindow(m_window), 96), 0};
    DwmExtendFrameIntoClientArea(m_window, &margins);
}

void TitleBar::Paint(HDC dc, const SettingsTheme& theme, const AppIcon& icon, int sidebarWidth) const {
    if (!m_window)
        return;
    RECT area{};
    GetClientRect(m_window, &area);
    area.bottom = theme.Scale(Height);
    HDC buffer = nullptr;
    auto paint = BeginBufferedPaint(dc, &area, BPBF_TOPDOWNDIB, nullptr, &buffer);
    if (paint)
        dc = buffer;
    SetDCBrushColor(dc, theme.Colors().Background);
    FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    area.right = theme.Scale(sidebarWidth);
    SetDCBrushColor(dc, theme.Colors().Sidebar);
    FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    icon.Draw(dc, {theme.Scale(10), theme.Scale(8), theme.Scale(26), theme.Scale(24)});
    theme.Text(dc, {theme.Scale(32), 0, area.right, area.bottom}, L"GlassDock", theme.Colors().Text,
               Font::BodySmall);
    PaintButtons(dc, theme);
    if (paint) {
        BufferedPaintSetAlpha(paint, nullptr, 255);
        EndBufferedPaint(paint, TRUE);
    }
}

void TitleBar::PaintButtons(HDC dc, const SettingsTheme& theme) const {
    auto group = ButtonArea(m_window, theme.Scale(Height));
    const auto& colors = theme.Colors();
    int saved = SaveDC(dc);
    for (int i = 0; i < 3; ++i) {
        RECT area{group.left + (group.right - group.left) * i / 3, 0,
                  group.left + (group.right - group.left) * (i + 1) / 3, group.bottom};
        bool hovered = m_hover == Buttons[i] && IsWindowEnabled(m_window);
        COLORREF fill = !hovered    ? colors.Background
                        : i == 2    ? colors.Danger
                        : m_pressed ? colors.Track
                                    : colors.Hover;
        SetDCBrushColor(dc, fill);
        FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        COLORREF ink = !IsWindowEnabled(m_window) ? colors.Disabled
                       : hovered && i == 2        ? RGB(255, 255, 255)
                                                  : colors.Text;
        HPEN pen = CreatePen(PS_SOLID, std::max(1, theme.Scale(1)), ink);
        auto oldPen = SelectObject(dc, pen);
        SelectObject(dc, GetStockObject(NULL_BRUSH));
        int size = theme.Scale(10), x = (area.left + area.right - size) / 2;
        int y = (area.top + area.bottom - size) / 2;
        if (i == 0) {
            MoveToEx(dc, x, y + size / 2, nullptr);
            LineTo(dc, x + size, y + size / 2);
        } else if (i == 1) {
            if (IsZoomed(m_window)) {
                int offset = theme.Scale(2);
                Rectangle(dc, x + offset, y, x + size, y + size - offset);
                SetDCBrushColor(dc, fill);
                RECT front{x, y + offset, x + size - offset, y + size};
                FillRect(dc, &front, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
                Rectangle(dc, front.left, front.top, front.right, front.bottom);
            } else
                Rectangle(dc, x, y, x + size, y + size);
        } else {
            MoveToEx(dc, x, y, nullptr);
            LineTo(dc, x + size, y + size);
            MoveToEx(dc, x + size - 1, y, nullptr);
            LineTo(dc, x - 1, y + size);
        }
        SelectObject(dc, oldPen);
        DeleteObject(pen);
    }
    RestoreDC(dc, saved);
}

void TitleBar::ButtonState(int hover, bool pressed) {
    if (std::find(std::begin(Buttons), std::end(Buttons), hover) == std::end(Buttons))
        hover = HTNOWHERE;
    if (m_hover == hover && m_pressed == pressed)
        return;
    m_hover = hover;
    m_pressed = pressed;
    auto area = ButtonArea(m_window, MulDiv(Height, GetDpiForWindow(m_window), 96));
    InvalidateRect(m_window, &area, FALSE);
}

LRESULT CALLBACK TitleBar::Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                     DWORD_PTR data) {
    auto& self = *reinterpret_cast<TitleBar*>(data);
    switch (message) {
    case WM_NCMOUSEMOVE: {
        self.ButtonState(static_cast<int>(wParam), self.m_pressed);
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE | TME_NONCLIENT, window, 0};
        TrackMouseEvent(&track);
        break;
    }
    case WM_NCLBUTTONDOWN:
        self.ButtonState(static_cast<int>(wParam), true);
        UpdateWindow(window);
        break;
    case WM_NCMOUSELEAVE:
    case WM_NCLBUTTONUP:
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
    case WM_SYSCOMMAND:
        self.ButtonState(HTNOWHERE, false);
        break;
    }
    if (message == WM_NCCALCSIZE && wParam) {
        auto& bounds = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam)->rgrc[0];
        LONG top = bounds.top;
        DefSubclassProc(window, message, wParam, lParam);
        UINT dpi = GetDpiForWindow(window);
        bounds.top = top + (IsZoomed(window) ? GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) +
                                                   GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi)
                                             : 0);
        return 0;
    }
    LRESULT result = 0;
    if (DwmDefWindowProc(window, message, wParam, lParam, &result))
        return result;
    switch (message) {
    case WM_NCHITTEST: {
        result = DefSubclassProc(window, message, wParam, lParam);
        if (result != HTCLIENT)
            return result;
        POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(window, &point);
        UINT dpi = GetDpiForWindow(window);
        int border =
            GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
        if (!IsZoomed(window) && point.y < border) {
            RECT area{};
            GetClientRect(window, &area);
            return point.x < border ? HTTOPLEFT : point.x >= area.right - border ? HTTOPRIGHT : HTTOP;
        }
        if (point.y < MulDiv(Height, dpi, 96))
            return point.x < MulDiv(30, dpi, 96) ? HTSYSMENU : HTCAPTION;
        return HTCLIENT;
    }
    case WM_ACTIVATE:
    case WM_DWMCOMPOSITIONCHANGED:
    case WM_DPICHANGED:
        self.Refresh();
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(window, Procedure, 0);
        self.m_window = nullptr;
        break;
    }
    return DefSubclassProc(window, message, wParam, lParam);
}
}
