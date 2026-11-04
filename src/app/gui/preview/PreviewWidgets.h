#pragma once
#include "theme/SettingsTheme.h"

namespace glass::gui::preview {
enum class PreviewWidget { None, Explorer, Menu, Tray, Start, QuickSettings, Notification, Calendar, Window };
void DrawPreviewWidget(HDC dc, const SettingsTheme& theme, RECT area, PreviewWidget kind, float glass);
} // namespace glass::gui::preview
