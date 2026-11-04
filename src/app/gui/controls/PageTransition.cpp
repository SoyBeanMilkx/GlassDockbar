#include "PageTransition.h"
#include <cmath>
#include <stdexcept>

namespace glass::gui::controls {
namespace {
void PaintChildren(HWND parent, HWND exclude, HDC dc) {
    for (HWND child = GetWindow(parent, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        if (child == exclude || !(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE))
            continue;
        RECT bounds{};
        GetWindowRect(child, &bounds);
        MapWindowPoints(nullptr, parent, reinterpret_cast<POINT*>(&bounds), 2);
        int saved = SaveDC(dc);
        if (IntersectClipRect(dc, bounds.left, bounds.top, bounds.right, bounds.bottom) != NULLREGION) {
            OffsetViewportOrgEx(dc, bounds.left, bounds.top, nullptr);
            HRGN region = CreateRectRgn(0, 0, 0, 0);
            if (GetWindowRgn(child, region) != ERROR) {
                POINT origin{};
                GetViewportOrgEx(dc, &origin);
                OffsetRgn(region, origin.x, origin.y);
                ExtSelectClipRgn(dc, region, RGN_AND);
            }
            DeleteObject(region);
            if (auto font = reinterpret_cast<HFONT>(SendMessageW(child, WM_GETFONT, 0, 0)))
                SelectObject(dc, font);
            SendMessageW(child, WM_PRINT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT | PRF_ERASEBKGND);
            PaintChildren(child, exclude, dc);
        }
        RestoreDC(dc, saved);
    }
}
} // namespace

PageTransition::~PageTransition() {
    if (m_window)
        DestroyWindow(m_window);
}

void PageTransition::Initialize(HWND parent, const SettingsTheme& theme, void* context,
                                void (*paint)(void*, HDC), int id) {
    m_parent = parent;
    m_theme = &theme;
    m_context = context;
    m_paint = paint;
    WNDCLASSW type{};
    type.lpfnWndProc = Procedure;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"GlassDockbar.PageTransition";
    RegisterClassW(&type);
    m_window =
        CreateWindowExW(WS_EX_NOACTIVATE, type.lpszClassName, L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 0, 0,
                        parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), type.hInstance, this);
    if (!m_window)
        throw std::runtime_error("Cannot create page transition");
}

void PageTransition::Begin(RECT bounds) {
    BOOL animations = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
    if (!m_window || !animations || !IsWindowVisible(m_parent) || IsIconic(m_parent)) {
        Cancel();
        return;
    }
    int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    HDC dc = GetDC(m_parent);
    m_fromDC = m_from.Ensure(dc, width, height);
    m_toDC = m_to.Ensure(dc, width, height);
    m_frameDC = m_frame.Ensure(dc, width, height);
    ReleaseDC(m_parent, dc);
    if (!m_fromDC || !m_toDC || !m_frameDC) {
        Cancel();
        return;
    }
    // A rapid tab change starts from the currently displayed blend, not an older page.
    if (m_active && EqualRect(&bounds, &m_bounds))
        Draw(m_fromDC);
    else {
        m_bounds = bounds;
        Capture(m_fromDC);
    }
    m_theme->Frames().Stop(m_window);
    m_progress.To(0, FrameClock::Now(), 0);
    m_active = true;
    SetWindowPos(m_window, HWND_TOP, bounds.left, bounds.top, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(m_window, nullptr, FALSE);
    UpdateWindow(m_window);
}

void PageTransition::Commit() {
    if (!m_active)
        return;
    Capture(m_toDC);
    m_progress.To(1, FrameClock::Now(), 200);
    m_theme->Frames().Start(m_window, Frame);
}

void PageTransition::Cancel() {
    if (!m_window || !m_active)
        return;
    m_active = false;
    m_theme->Frames().Stop(m_window);
    ShowWindow(m_window, SW_HIDE);
    RedrawWindow(m_parent, &m_bounds, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE);
}

void PageTransition::Capture(HDC dc) {
    int saved = SaveDC(dc);
    SetViewportOrgEx(dc, -m_bounds.left, -m_bounds.top, nullptr);
    IntersectClipRect(dc, m_bounds.left, m_bounds.top, m_bounds.right, m_bounds.bottom);
    m_paint(m_context, dc);
    PaintChildren(m_parent, m_window, dc);
    RestoreDC(dc, saved);
}

void PageTransition::Draw(HDC dc) {
    int width = m_bounds.right - m_bounds.left, height = m_bounds.bottom - m_bounds.top;
    RECT area{0, 0, width, height};
    SetDCBrushColor(m_frameDC, m_theme->Colors().Background);
    FillRect(m_frameDC, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    // MD fade-through: the outgoing content disappears before incoming text appears.
    // Blend whole pages at their native pixel size; never scale text during a transition.
    float t = m_progress.value;
    bool outgoing = t < .35f;
    float opacity = outgoing ? 1 - t / .35f : (t - .35f) / .65f;
    BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(opacity * 255)), 0};
    AlphaBlend(m_frameDC, 0, 0, width, height, outgoing ? m_fromDC : m_toDC, 0, 0, width, height, blend);
    BitBlt(dc, 0, 0, width, height, m_frameDC, 0, 0, SRCCOPY);
}

bool PageTransition::Frame(HWND window, double now) {
    auto* self = reinterpret_cast<PageTransition*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!self || !self->m_active)
        return false;
    if (!self->m_progress.Advance(now)) {
        self->Cancel();
        return false;
    }
    InvalidateRect(window, nullptr, FALSE);
    return true;
}

LRESULT CALLBACK PageTransition::Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE)
        SetWindowLongPtrW(
            window, GWLP_USERDATA,
            reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
    auto* self = reinterpret_cast<PageTransition*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (self) {
        if (message == WM_PAINT) {
            PAINTSTRUCT paint{};
            self->Draw(BeginPaint(window, &paint));
            EndPaint(window, &paint);
            return 0;
        }
        if (message == WM_PRINT || message == WM_PRINTCLIENT) {
            self->Draw(reinterpret_cast<HDC>(wParam));
            return 0;
        }
        if (message == WM_ERASEBKGND)
            return 1;
        if (message == WM_NCHITTEST)
            return HTTRANSPARENT;
        if (message == WM_NCDESTROY) {
            self->m_theme->Frames().Stop(window);
            self->m_window = nullptr;
            self->m_active = false;
        }
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
} // namespace glass::gui::controls
