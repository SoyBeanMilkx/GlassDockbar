#include "Control.h"
#include <objidl.h>

#include <gdiplus.h>

namespace glass::gui::controls {
namespace {
class SwitchButton final : public Control {
public:
    using Control::Control;

private:
    void Changed(UINT) override {
        Animate(2, SendMessageW(window, BM_GETCHECK, 0, 0) == BST_CHECKED ? 1.f : 0.f, 220);
        Animate(1, SendMessageW(window, BM_GETSTATE, 0, 0) & BST_PUSHED ? 1.f : 0.f, 90);
    }
    void Paint(HDC dc) const override {
        auto scale = [&](int n) { return theme.Scale(n); };
        COLORREF rail = Mix(theme.Colors().Outline, theme.Colors().Accent, motion[2].value);
        rail = Mix(rail, Mix(rail, theme.Colors().Text, .10f), motion[0].value);
        if (!IsWindowEnabled(window))
            rail = Mix(rail, theme.Colors().Card, .55f);
        RECT track{scale(3), scale(5), scale(47), scale(29)};
        theme.Round(dc, track, scale(12), rail, rail);
        float x = scale(6) + scale(20) * motion[2].value;
        float inset = scale(1) * motion[1].value;
        Gdiplus::Graphics graphics(dc);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255, 255));
        graphics.FillEllipse(&brush, x - inset, float(scale(8)), scale(18) + 2 * inset, float(scale(18)));
        Focus(dc);
    }
};
}
void AttachSwitchButton(HWND window, const SettingsTheme& theme) {
    new SwitchButton(window, theme);
}
}
