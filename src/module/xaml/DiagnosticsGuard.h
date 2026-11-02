#pragma once

#include <windows.h>

namespace glass {

class DiagnosticsGuard {
public:
    static HRESULT Install();
    DiagnosticsGuard();
    ~DiagnosticsGuard();
    DiagnosticsGuard(const DiagnosticsGuard&) = delete;
    DiagnosticsGuard& operator=(const DiagnosticsGuard&) = delete;

private:
    bool m_previous;
};

}
