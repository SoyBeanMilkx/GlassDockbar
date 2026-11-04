#pragma once

#include "VisualTreeWatcher.h"

namespace glass {

class DiagnosticsSession {
public:
    explicit DiagnosticsSession(IUnknown* site);
    ~DiagnosticsSession();
    HRESULT Start();
    HRESULT Stop();
    bool IsActive() const {
        return m_active;
    }

private:
    ComPtr<IXamlDiagnostics> m_diagnostics;
    ComPtr<IVisualTreeService3> m_tree;
    ComPtr<VisualTreeWatcher> m_watcher;
    HRESULT m_result;
    bool m_active = false;
};

}
