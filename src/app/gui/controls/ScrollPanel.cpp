#include "Events.h"
#include "Control.h"
#include <cmath>
#include <stdexcept>

namespace glass::gui::controls {
namespace {
class ScrollPanel final : public Control {
public:
    ScrollPanel(HWND window, const SettingsTheme& theme, void* context, void (*paint)(void*, HDC))
        : Control(window, theme, true, false), m_context(context), m_paint(paint) {}
    void Invalidate() {
        m_dirty = true;
        Repaint();
    }
    void ScrollTo(HWND content, int offset, bool animate) {
        m_content = content;
        Animate(1, static_cast<float>(offset), animate ? 120 : 0, true);
        OnFrame();
    }

private:
    bool OnFrame() override {
        if (!m_content)
            return false;
        int offset = static_cast<int>(std::lround(motion[1].value));
        if (offset == m_offset)
            return false;
        m_offset = offset;
        // The page keeps stable local coordinates and cached pixels. Scroll one
        // clipped container instead of laying out every label, input and preview.
        SetWindowPos(m_content, nullptr, 0, -offset, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return false;
    }
    void Paint(HDC dc) const override {
        RECT bounds = Bounds();
        if (!m_paint) {
            SetDCBrushColor(dc, theme.Colors().Background);
            FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            return;
        }
        if (bounds.right != m_width || bounds.bottom != m_height) {
            m_width = bounds.right;
            m_height = bounds.bottom;
            m_dirty = true;
        }
        HDC buffer = m_buffer.Ensure(dc, m_width, m_height);
        if (!buffer) {
            m_paint(m_context, dc);
            return;
        }
        if (m_dirty) {
            m_paint(m_context, buffer);
            m_dirty = false;
        }
        BitBlt(dc, 0, 0, m_width, m_height, buffer, 0, 0, SRCCOPY);
    }
    void* m_context;
    void (*m_paint)(void*, HDC);
    HWND m_content = nullptr;
    int m_offset = 0;
    // Native themed controls can request the same parent background many times in one frame.
    mutable PaintBuffer m_buffer;
    mutable int m_width = 0, m_height = 0;
    mutable bool m_dirty = true;
};

LRESULT CALLBACK Relay(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    switch (message) {
    case WM_COMMAND:
    case WM_NOTIFY:
    case WM_DRAWITEM:
    case WM_MEASUREITEM:
    case WM_HSCROLL:
    case WM_MOUSEWHEEL:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORBTN:
    case FocusChanged:
    case Shortcut:
        return SendMessageW(GetParent(window), message, wParam, lParam);
    case WM_NCDESTROY:
        RemoveWindowSubclass(window, Relay, id);
        break;
    }
    return DefSubclassProc(window, message, wParam, lParam);
}
} // namespace

void InvalidateScrollPanel(HWND window) {
    if (auto* panel = dynamic_cast<ScrollPanel*>(Control::Find(window)))
        panel->Invalidate();
    else
        InvalidateRect(window, nullptr, FALSE);
}

void ScrollPanelTo(HWND viewport, HWND content, int offset, bool animate) {
    if (auto* panel = dynamic_cast<ScrollPanel*>(Control::Find(viewport)))
        panel->ScrollTo(content, offset, animate);
}

HWND CreateScrollPanel(HWND parent, int id, const SettingsTheme& theme, void* context,
                       void (*paint)(void*, HDC)) {
    // A container must own its client DC; STATIC's parent-DC semantics are for leaf labels.
    constexpr wchar_t ClassName[] = L"GlassDockbar.ScrollPanel";
    WNDCLASSW type{};
    type.lpfnWndProc = DefWindowProcW;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = ClassName;
    if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Cannot register settings viewport");
    HWND panel = CreateWindowExW(WS_EX_CONTROLPARENT, ClassName, L"设置内容",
                                 WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0,
                                 parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                 GetModuleHandleW(nullptr), nullptr);
    if (!panel || !SetWindowSubclass(panel, Relay, 1, 0))
        throw std::runtime_error("Cannot create settings viewport");
    new ScrollPanel(panel, theme, context, paint);
    return panel;
}
} // namespace glass::gui::controls
