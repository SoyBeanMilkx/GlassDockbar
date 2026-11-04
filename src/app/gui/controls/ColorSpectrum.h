#pragma once
#include "theme/SettingsTheme.h"

namespace glass::gui::controls {
struct Hsv {
    float hue = 0, saturation = 0, value = 0;
    static Hsv FromColor(COLORREF color);
    COLORREF Color() const;
};
void AttachColorSpectrum(HWND window, const SettingsTheme& theme, bool hue = false);
void SetSpectrumColor(HWND window, Hsv color);
Hsv SpectrumColor(HWND window);
}
