#include "DiagnosticsSession.h"
#include "DiagnosticsGuard.h"
#include "diag/Log.h"
#include "module/UiSession.h"

namespace glass {

DiagnosticsSession::DiagnosticsSession(IUnknown* site) {
    m_result = site->QueryInterface(IID_PPV_ARGS(m_diagnostics.GetAddressOf()));
    diag::Interface("IXamlDiagnostics", __uuidof(IXamlDiagnostics), m_result, L"diagnostics site");
    if (SUCCEEDED(m_result)) {
        m_result = site->QueryInterface(IID_PPV_ARGS(m_tree.GetAddressOf()));
        diag::Interface("IVisualTreeService3", __uuidof(IVisualTreeService3), m_result, L"diagnostics site");
    }
}

DiagnosticsSession::~DiagnosticsSession() {
    Stop();
}

HRESULT DiagnosticsSession::Start() {
    if (m_active || FAILED(m_result)) {
        return m_result;
    }
    HRESULT hr = DiagnosticsGuard::Install();
    if (FAILED(hr)) {
        return hr;
    }
    m_watcher.Attach(new VisualTreeWatcher(m_diagnostics.Get()));
    DiagnosticsGuard guard;
    hr = m_tree->AdviseVisualTreeChange(m_watcher.Get());
    diag::Write(FAILED(hr) ? diag::Level::Error : diag::Level::Info, "xaml", "tree.subscribe",
                diag::Code::HResult(hr));
    m_active = SUCCEEDED(hr);
    if (!m_active) {
        m_watcher.Reset();
    }
    Log(L"Taskbar observation started", hr);
    return hr;
}

HRESULT DiagnosticsSession::Stop() {
    if (!m_active) {
        return S_OK;
    }
    HRESULT hr = m_tree->UnadviseVisualTreeChange(m_watcher.Get());
    if (SUCCEEDED(hr)) {
        m_active = false;
        m_watcher.Reset();
    }
    Log(L"Taskbar observation stopped", hr);
    return hr;
}

} // namespace glass
