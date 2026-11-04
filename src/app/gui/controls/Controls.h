#pragma once
#include "theme/SettingsTheme.h"

namespace glass::gui::controls {
void InvalidateControl(HWND window);

void AttachInput(HWND window, const SettingsTheme& theme);
void AttachLabel(HWND window, const SettingsTheme& theme);
void AttachSwitchButton(HWND window, const SettingsTheme& theme);
void AttachSlider(HWND window, const SettingsTheme& theme);
void AttachScrollBar(HWND window, const SettingsTheme& theme);
enum class ButtonStyle { Outlined, Filled, Text };
void AttachActionButton(HWND window, const SettingsTheme& theme, ButtonStyle style = ButtonStyle::Outlined,
                        bool dialog = false);
enum class NavigationIcon { Effects, Layout, About };
void AttachNavigationItem(HWND window, const SettingsTheme& theme, NavigationIcon icon);
void SetButtonSwatch(HWND window, COLORREF color);
void AttachLinkButton(HWND window, const SettingsTheme& theme);
void AttachComboBox(HWND window, const SettingsTheme& theme);
void SelectNavigationItem(HWND window, bool selected);
bool PaintNotification(const NMHDR* notification);
bool DrawComboItem(const DRAWITEMSTRUCT& item);
HWND CreateScrollPanel(HWND parent, int id, const SettingsTheme& theme, void* context,
                       void (*paint)(void*, HDC));
void InvalidateScrollPanel(HWND window);
void ScrollPanelTo(HWND viewport, HWND content, int offset, bool animate);

} // namespace glass::gui::controls
