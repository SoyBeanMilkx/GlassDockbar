#pragma once

#include <atomic>
#include <windows.h>

namespace glass {

// Bounds synchronous marshaled COM calls on this thread. Nested scopes share the deadline.
class ComTimeout {
public:
    explicit ComTimeout(DWORD milliseconds) noexcept;
    ~ComTimeout();
    ComTimeout(const ComTimeout&) = delete;
    ComTimeout& operator=(const ComTimeout&) = delete;
    HRESULT Status() const {
        return m_result;
    }

private:
    static void CALLBACK Cancel(PTP_CALLBACK_INSTANCE, void* context, PTP_TIMER);
    PTP_TIMER m_timer = nullptr;
    DWORD m_thread = GetCurrentThreadId();
    HRESULT m_result = E_UNEXPECTED;
    std::atomic<bool> m_reported{false};
};

}
