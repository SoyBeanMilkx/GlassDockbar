#pragma once
#include <vector>
#include <windows.h>

namespace glass::menu {
struct MenuBounds {
    RECT window{};
    POINT client{};
    SIZE size{};
    bool Read(HWND popup);
};

class ClassicPaint {
public:
    bool Present(HWND popup, HMENU menu, HBRUSH glass, HDC target);
    LRESULT DrawItem(HWND owner, WPARAM argument, DRAWITEMSTRUCT& item, HBRUSH glass);
    void Invalidate() {
        m_dirty = true;
    }
    bool Busy() const {
        return m_busy;
    }
    void Select(bool pointer) {
        m_pointer = pointer;
        Invalidate();
    }

private:
    bool Capture(HWND popup, HMENU menu, HDC target, SIZE size);
    std::vector<RGBQUAD> m_ink;
    MenuBounds m_bounds{};
    bool m_dirty = true;
    bool m_busy = false;
    bool m_backgroundOnly = false;
    bool m_pointer = false;
};
}
