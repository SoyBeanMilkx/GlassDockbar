#include "ClassicPresentation.h"
#include <dwmapi.h>

namespace glass::menu {
ClassicPresentation::~ClassicPresentation() {
    Restore();
}

bool ClassicPresentation::Begin() {
    if (m_timer || m_native)
        return !m_native;
    DWORD cloaked = 0;
    BOOL hide = TRUE;
    if (SUCCEEDED(DwmGetWindowAttribute(m_window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && !cloaked) {
        m_timer = SetTimer(m_window, reinterpret_cast<UINT_PTR>(this), 16, nullptr);
        if (m_timer && SUCCEEDED(DwmSetWindowAttribute(m_window, DWMWA_CLOAK, &hide, sizeof(hide)))) {
            m_deadline = GetTickCount64() + 750;
            return true;
        }
        if (m_timer)
            KillTimer(m_window, m_timer);
        m_timer = 0;
    }
    m_native = true;
    return false;
}

void ClassicPresentation::Ready() {
    if (m_native)
        return;
    if (!m_ready) {
        COLORREF previous = DWMWA_COLOR_DEFAULT;
        if (FAILED(DwmGetWindowAttribute(m_window, DWMWA_BORDER_COLOR, &previous, sizeof(previous))))
            previous = DWMWA_COLOR_DEFAULT;
        const COLORREF none = DWMWA_COLOR_NONE;
        m_borderChanged = SUCCEEDED(DwmSetWindowAttribute(m_window, DWMWA_BORDER_COLOR, &none, sizeof(none)));
        m_border = previous;
        m_ready = true;
    }
    if (m_timer && !(GetWindowLongPtrW(m_window, GWL_EXSTYLE) & WS_EX_LAYERED)) {
        GdiFlush();
        Reveal();
    }
}

bool ClassicPresentation::Tick(WPARAM timer) {
    if (!m_timer || timer != m_timer)
        return false;
    if (GetTickCount64() >= m_deadline)
        Restore();
    return true;
}

void ClassicPresentation::Reveal() {
    if (!m_timer)
        return;
    KillTimer(m_window, m_timer);
    m_timer = 0;
    BOOL hide = FALSE;
    DwmSetWindowAttribute(m_window, DWMWA_CLOAK, &hide, sizeof(hide));
}

void ClassicPresentation::Restore() {
    m_native = true;
    if (m_borderChanged) {
        DwmSetWindowAttribute(m_window, DWMWA_BORDER_COLOR, &m_border, sizeof(m_border));
        m_borderChanged = false;
    }
    Reveal();
}
}
