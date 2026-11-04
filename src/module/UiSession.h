#pragma once

#include "EffectHost.h"
#include "xaml/diagnostics/DiagnosticsLifetime.h"
#include <Protocol.h>
#include <xamlom.h>

namespace glass {

class UiSession {
public:
    static UiSession& Current();
    static Response Configure(const Request& request);
    static HRESULT ClearElements();
    void OnTreeChange(IXamlDiagnostics* diagnostics, ParentChildRelation relation, VisualElement element,
                      VisualMutationType mutation);

private:
    UiSession();
    ~UiSession();
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    HRESULT Update(bool reset);
    void ScheduleUpdate();
    void FlushRetired();

    ElementRegistry m_elements{EffectHost::IsRootType};
    EffectHost m_effects;
    DiagnosticsLifetime m_lifetime;
    HWND m_window = nullptr;
    unsigned m_created = 0;
    unsigned m_removed = 0;
    bool m_pending = false;
    bool m_treeDirty = true;
    HRESULT m_lastResult = S_OK;
};

} // namespace glass
