#pragma once

#include "module/xaml/XamlValue.h"
#include <atomic>
#include <xamlom.h>

namespace glass {

class VisualTreeWatcher final : public IVisualTreeServiceCallback2 {
public:
    explicit VisualTreeWatcher(IXamlDiagnostics* diagnostics) : m_diagnostics(diagnostics) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** value) override;
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++m_references;
    }
    ULONG STDMETHODCALLTYPE Release() override;
    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation relation, VisualElement element,
                                                 VisualMutationType mutation) override;
    HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle, VisualElementState, LPCWSTR) override;

private:
    std::atomic<ULONG> m_references{1};
    ComPtr<IXamlDiagnostics> m_diagnostics;
};

}
