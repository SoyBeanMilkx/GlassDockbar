#include "FrameClock.h"
#include "utils/Handle.h"
#include <algorithm>
#include <chrono>
#include <dwmapi.h>
#include <stdexcept>
#include <vector>

namespace glass::gui::controls {

struct FrameClock::State {
    struct Entry {
        HWND window;
        Callback callback;
    };
    std::vector<Entry> active;
    HWND window = nullptr;
    HDESK desktop = GetThreadDesktop(GetCurrentThreadId());
    Handle stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    Handle wake{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    Handle painted{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
    Handle timer{
        CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)};
    Handle thread;

    State() {
        if (!timer)
            timer.Reset(CreateWaitableTimerW(nullptr, FALSE, nullptr));
        if (!stop || !wake || !painted || !timer)
            throw std::runtime_error("Cannot create animation clock");
        WNDCLASSW type{};
        type.lpfnWndProc = Procedure;
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = L"GlassDockbar.FrameClock";
        RegisterClassW(&type);
        window = CreateWindowExW(0, type.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                 type.hInstance, this);
        if (!window)
            throw std::runtime_error("Cannot create animation dispatcher");
        thread.Reset(CreateThread(nullptr, 0, Run, this, 0, nullptr));
        if (!thread) {
            DestroyWindow(window);
            throw std::runtime_error("Cannot start animation clock");
        }
    }
    ~State() {
        SetEvent(stop.Get());
        WaitForSingleObject(thread.Get(), INFINITE);
        DestroyWindow(window);
    }
    void Remove(HWND control) {
        std::erase_if(active, [control](const Entry& item) { return item.window == control; });
        if (active.empty())
            ResetEvent(wake.Get());
    }
    void Frame() {
        auto snapshot = active;
        std::vector<HWND> roots;
        double now = Now();
        for (const auto& item : snapshot) {
            if (std::none_of(active.begin(), active.end(),
                             [&](const Entry& current) { return current.window == item.window; }))
                continue;
            HWND root = GetAncestor(item.window, GA_ROOT);
            if (!item.callback(item.window, now))
                Remove(item.window);
            if (root && std::find(roots.begin(), roots.end(), root) == roots.end())
                roots.push_back(root);
        }
        // WM_PAINT is low priority too: finish the dirty controls in this frame, before more input.
        for (HWND root : roots)
            RedrawWindow(root, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN | RDW_NOERASE);
        GdiFlush();
        SetEvent(painted.Get());
    }
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        auto* self = reinterpret_cast<State*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == Message && self) {
            self->Frame();
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
    static DWORD WINAPI Run(void* context) {
        auto& self = *static_cast<State*>(context);
        SetThreadDesktop(self.desktop);
        HANDLE idle[]{self.stop.Get(), self.wake.Get()};
        HANDLE frame[]{self.stop.Get(), self.painted.Get()};
        HANDLE fallback[]{self.stop.Get(), self.timer.Get()};
        while (WaitForMultipleObjects(2, idle, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
            DWM_TIMING_INFO timing{};
            timing.cbSize = sizeof(timing);
            double interval = SUCCEEDED(DwmGetCompositionTimingInfo(nullptr, &timing)) &&
                                      timing.rateRefresh.uiNumerator && timing.rateRefresh.uiDenominator
                                  ? 1000.0 * timing.rateRefresh.uiDenominator / timing.rateRefresh.uiNumerator
                                  : 1000.0 / 60;
            interval = std::clamp(interval, 1000.0 / 240, 1000.0 / 30);
            double deadline = Now();
            while (WaitForSingleObject(self.wake.Get(), 0) == WAIT_OBJECT_0) {
                // Fixed deadlines avoid adding rendering cost to every frame interval.
                // At most one UI frame is outstanding; missed frames never build a message backlog.
                deadline += interval;
                double now = Now();
                if (deadline <= now)
                    deadline = now + interval;
                LARGE_INTEGER due{};
                due.QuadPart = -static_cast<LONGLONG>((deadline - now) * 10000);
                if (!SetWaitableTimer(self.timer.Get(), &due, 0, nullptr, nullptr, FALSE) ||
                    WaitForMultipleObjects(2, fallback, FALSE, INFINITE) != WAIT_OBJECT_0 + 1)
                    return 0;
                if (WaitForSingleObject(self.wake.Get(), 0) != WAIT_OBJECT_0)
                    break;
                if (!PostMessageW(self.window, Message, 0, 0) ||
                    WaitForMultipleObjects(2, frame, FALSE, INFINITE) != WAIT_OBJECT_0 + 1)
                    return 0;
            }
        }
        return 0;
    }
};

FrameClock::FrameClock() = default;
FrameClock::~FrameClock() = default;
double FrameClock::Now() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
void FrameClock::Start(HWND window, Callback callback) {
    if (!m_state)
        m_state = std::make_unique<State>();
    auto& state = *m_state;
    if (std::none_of(state.active.begin(), state.active.end(),
                     [window](const State::Entry& item) { return item.window == window; }))
        state.active.push_back({window, callback});
    SetEvent(state.wake.Get());
}
void FrameClock::Stop(HWND window) {
    if (m_state)
        m_state->Remove(window);
}
}
