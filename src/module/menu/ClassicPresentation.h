#pragma once
#include <windows.h>

namespace glass::menu {
class ClassicPresentation {
public:
    explicit ClassicPresentation(HWND window) : m_window(window) {}
    ~ClassicPresentation();
    bool Begin();
    void Ready();
    bool Tick(WPARAM timer);
    void Restore();
    bool Native() const {
        return m_native;
    }
    bool Waiting() const {
        return m_timer != 0;
    }

private:
    void Reveal();
    HWND m_window;
    UINT_PTR m_timer = 0;
    ULONGLONG m_deadline = 0;
    COLORREF m_border{};
    bool m_ready = false;
    bool m_borderChanged = false;
    bool m_native = false;
};
}
