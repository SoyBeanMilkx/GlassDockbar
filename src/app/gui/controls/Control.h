#pragma once
#include "Controls.h"
#include "PaintBuffer.h"
#include <algorithm>
#include <array>

namespace glass::gui::controls {

// Retarget from the current position, including during a rapid direction reversal.
class Transition {
public:
    float value = 0;
    bool Advance(double now) {
        float t = duration ? std::clamp(float(now - started) / duration, 0.0f, 1.0f) : 1.0f;
        float progress = easeOut ? 1 - (1 - t) * (1 - t) * (1 - t) : t * t * (3 - 2 * t);
        value = from + (target - from) * progress;
        return t < 1 && from != target;
    }
    bool To(float next, double now, unsigned milliseconds, bool decelerate = false) {
        Advance(now);
        if (target == next && (milliseconds || value == target))
            return false;
        from = value;
        target = next;
        started = now;
        duration = milliseconds;
        easeOut = decelerate;
        Advance(now);
        return true;
    }
    void Finish() {
        value = from = target;
        duration = 0;
    }

private:
    float from = 0, target = 0;
    double started = 0;
    unsigned duration = 0;
    bool easeOut = false;
};

COLORREF Mix(COLORREF from, COLORREF to, float amount);

// Owns the native subclass; animations share the view's clock and remain on the UI thread.
class Control {
public:
    Control(HWND window, const SettingsTheme& theme, bool customPaint = true, bool pointerFeedback = true);
    virtual ~Control() = default;
    static Control* Find(HWND window);

protected:
    HWND window;
    const SettingsTheme& theme;
    bool hot = false;
    std::array<Transition, 6> motion;
    void Animate(size_t channel, float target, unsigned duration = 160, bool easeOut = false);
    void Repaint();
    void RequestFrame();
    RECT Bounds() const;
    void Focus(HDC dc) const;
    virtual void Paint(HDC) const {}
    virtual void Changed(UINT) {}
    virtual bool OnFrame() {
        return false;
    }
    virtual bool Message(UINT, WPARAM, LPARAM, LRESULT&) {
        return false;
    }

private:
    friend bool PaintNotification(const NMHDR* notification);
    friend void InvalidateControl(HWND window);
    static LRESULT CALLBACK Procedure(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR) noexcept;
    void Render(HDC dc) const;
    static bool Frame(HWND window, double now);
    bool Tick(double now);
    void Settle();
    bool m_custom, m_pointerFeedback;
    mutable PaintBuffer m_buffer;
    mutable bool m_dirty = true;
};

}
