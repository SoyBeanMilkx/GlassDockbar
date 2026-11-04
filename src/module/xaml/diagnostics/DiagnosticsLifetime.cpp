#include "DiagnosticsLifetime.h"
#include "utils/Logging.h"

namespace glass {

void DiagnosticsLifetime::Attach(IXamlDiagnostics* diagnostics) {
    if (m_checked) {
        return;
    }
    constexpr IID runtimeId = {0x735941a2, 0x3ee3, 0x495a, {0x8d, 0xa9, 0x97, 0x26, 0x27, 0x00, 0x30, 0x75}};
    HRESULT hr = diagnostics->QueryInterface(runtimeId, reinterpret_cast<void**>(m_runtime.GetAddressOf()));
    m_checked = true;
    if (FAILED(hr)) {
        Log(L"Diagnostic cache cleanup is unavailable on this system", hr);
    }
}

void DiagnosticsLifetime::Retire(std::uint64_t source) {
    if (source && m_runtime) {
        m_pending.insert(source);
    }
}

void DiagnosticsLifetime::Flush(const std::function<bool(std::uint64_t)>& isCurrent) {
    auto pending = std::move(m_pending);
    m_pending.clear();
    if (!m_runtime) {
        return;
    }
    for (auto source : pending) {
        if (!isCurrent(source)) {
            m_runtime->UnregisterInstance(source);
        }
    }
}

void DiagnosticsLifetime::Reset() {
    m_pending.clear();
    m_runtime.Reset();
    m_checked = false;
}

}
