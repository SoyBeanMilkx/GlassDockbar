#pragma once
#include "theme/SettingsTheme.h"
#include <memory>

namespace glass::gui::controls {
inline constexpr UINT ComboPopupChanged = WM_APP + 0x312;
// The list is rendered once and animated as one window, including its background.
class ComboPopup {
public:
    ComboPopup(HWND field, const SettingsTheme& theme);
    ~ComboPopup();
    bool Handle(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result);
    bool IsOpen() const;

private:
    struct State;
    std::unique_ptr<State> m_state;
};
}
