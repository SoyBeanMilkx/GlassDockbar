#include "ComTimeout.h"
#include "diag/Log.h"
#include <cwchar>
#include <objbase.h>

namespace glass {
namespace {
thread_local ComTimeout* activeTimeout = nullptr;
}

ComTimeout::ComTimeout(DWORD milliseconds) noexcept {
    if (!milliseconds || milliseconds == INFINITE) {
        m_result = E_INVALIDARG;
        return;
    }
    if (activeTimeout) {
        m_result = S_FALSE;
        return;
    }
    m_timer = CreateThreadpoolTimer(Cancel, this, nullptr);
    if (!m_timer) {
        m_result = HRESULT_FROM_WIN32(GetLastError());
        return;
    }
    m_result = CoEnableCallCancellation(nullptr);
    if (FAILED(m_result))
        return;
    activeTimeout = this;
    LARGE_INTEGER delay{};
    delay.QuadPart = -static_cast<LONGLONG>(milliseconds) * 10000;
    FILETIME due{delay.LowPart, static_cast<DWORD>(delay.HighPart)};
    // Retry across local teardown work and any subsequent marshaled releases.
    SetThreadpoolTimer(m_timer, &due, 100, 0);
}

ComTimeout::~ComTimeout() {
    if (m_timer) {
        SetThreadpoolTimer(m_timer, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(m_timer, TRUE);
        CloseThreadpoolTimer(m_timer);
    }
    if (m_timer && SUCCEEDED(m_result)) {
        CoDisableCallCancellation(nullptr);
        activeTimeout = nullptr;
    }
}

void CALLBACK ComTimeout::Cancel(PTP_CALLBACK_INSTANCE, void* context, PTP_TIMER) {
    auto& self = *static_cast<ComTimeout*>(context);
    HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HRESULT result = CoCancelCall(self.m_thread, 0);
    if (!self.m_reported.exchange(true)) {
        wchar_t detail[64]{};
        std::swprintf(detail, 64, L"thread_id=%lu", self.m_thread);
        diag::Write(diag::Level::Warning, "com", "call.timeout", diag::Code::HResult(result), detail);
    }
    if (SUCCEEDED(apartment))
        CoUninitialize();
}

}
