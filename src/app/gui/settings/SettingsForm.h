#pragma once
#include "SettingsDraft.h"
#include <span>
#include <windows.h>

namespace glass::gui {
struct FieldBinding {
    Setting field;
    int id, page;
    const wchar_t* hint;
};
std::span<const FieldBinding> FieldBindings();
const FieldBinding* Binding(int id);
int ControlId(Setting field);

class SettingsForm {
public:
    void Bind(int id, HWND control);
    void Show(const AppSettings& settings);
    bool Changed(int id);
    void Normalize(int id);
    void Select(GlassComponent component);
    void Enable(bool busy);
    void SetColor(int id, std::uint32_t color);
    std::uint32_t Color(int id) const;
    void WidthLimit(int maximum);
    SettingsDraft& Draft() {
        return m_draft;
    }
    const SettingsDraft& Draft() const {
        return m_draft;
    }
    bool Loading() const {
        return m_loading;
    }

private:
    void Refresh(bool materialOnly = false);
    void Write(const FieldBinding& binding, HWND control);
    SettingsDraft m_draft;
    std::map<int, HWND> m_controls;
    bool m_loading = false, m_busy = false;
};
} // namespace glass::gui
