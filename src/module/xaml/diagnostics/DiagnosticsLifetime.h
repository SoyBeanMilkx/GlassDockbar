#pragma once

#include "module/xaml/XamlValue.h"
#include <cstdint>
#include <functional>
#include <unordered_set>
#include <xamlom.h>

namespace glass {

// Optional runtime contract for releasing the diagnostic cache after a removal callback returns.
struct DiagnosticsRuntime : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE UnregisterInstance(InstanceHandle handle) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetDispatcherQueueForObject(InstanceHandle handle, void** queue) = 0;
};

class DiagnosticsLifetime {
public:
    void Attach(IXamlDiagnostics* diagnostics);
    void Retire(std::uint64_t source);
    void Flush(const std::function<bool(std::uint64_t)>& isCurrent);
    void Reset();

private:
    ComPtr<DiagnosticsRuntime> m_runtime;
    std::unordered_set<std::uint64_t> m_pending;
    bool m_checked = false;
};

}
