#pragma once
#include <memory>
#include <windows.h>

namespace glass::gui::controls {

// One clock per settings view. All callbacks and painting stay on the UI thread.
class FrameClock {
public:
    using Callback = bool (*)(HWND, double);
    static constexpr UINT Message = WM_APP + 0x310;
    FrameClock();
    ~FrameClock();
    FrameClock(const FrameClock&) = delete;
    FrameClock& operator=(const FrameClock&) = delete;
    static double Now();
    void Start(HWND window, Callback callback);
    void Stop(HWND window);

private:
    struct State;
    std::unique_ptr<State> m_state;
};
}
