#pragma once
#include "Control.h"

namespace glass::gui::controls {

// A page is rendered once per destination. Animation only blends cached pixels;
// native inputs, preview rendering and layout never run from the animation callback.
class PageTransition {
public:
    ~PageTransition();
    void Initialize(HWND parent, const SettingsTheme& theme, void* context, void (*paint)(void*, HDC),
                    int id);
    void Begin(RECT bounds);
    void Commit();
    void Cancel();

private:
    void Capture(HDC dc);
    void Draw(HDC dc);
    static bool Frame(HWND window, double now);
    static LRESULT CALLBACK Procedure(HWND, UINT, WPARAM, LPARAM);
    HWND m_window = nullptr, m_parent = nullptr;
    const SettingsTheme* m_theme = nullptr;
    void* m_context = nullptr;
    void (*m_paint)(void*, HDC) = nullptr;
    RECT m_bounds{};
    bool m_active = false;
    Transition m_progress;
    PaintBuffer m_from, m_to, m_frame;
    HDC m_fromDC = nullptr, m_toDC = nullptr, m_frameDC = nullptr;
};
} // namespace glass::gui::controls
