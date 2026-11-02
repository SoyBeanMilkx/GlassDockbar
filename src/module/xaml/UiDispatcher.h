#pragma once

#include "DiagnosticsLifetime.h"
#include "module/shell/NotificationCenter.h"
#include "module/shell/QuickSettings.h"
#include "module/shell/StartMenu.h"
#include "module/shell/SearchPanel.h"
#include "module/taskbar/TaskbarInstance.h"
#include <Protocol.h>
#include <xamlom.h>

namespace glass {

class UiDispatcher {
public:
    static UiDispatcher& Current();
    static Response Configure(const Request& request);
    static HRESULT ClearElements();
    static HRESULT Post(DWORD threadId, std::function<void()> action);
    void OnTreeChange(IXamlDiagnostics* diagnostics, ParentChildRelation relation, VisualElement element,
                      VisualMutationType mutation);

private:
    UiDispatcher();
    ~UiDispatcher();
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    HRESULT Update(bool reset);
    void ScheduleUpdate();
    void FlushRetired();

    ElementRegistry m_elements{[](std::wstring_view type) {
        return TaskbarInstance::IsRootType(type) || QuickSettings::IsRootType(type) ||
               NotificationCenter::IsRootType(type) || StartMenu::IsRootType(type) || SearchPanel::IsRootType(type);
    }};
    TaskbarInstance m_taskbar;
    QuickSettings m_quickSettings;
    NotificationCenter m_notificationCenter;
    StartMenu m_startMenu;
    SearchPanel m_searchPanel;
    DiagnosticsLifetime m_lifetime;
    HWND m_window = nullptr;
    unsigned m_created = 0;
    unsigned m_removed = 0;
    bool m_pending = false;
    bool m_treeDirty = true;
    HRESULT m_lastResult = S_OK;
};

} // namespace glass
