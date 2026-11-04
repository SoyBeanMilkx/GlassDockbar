#include "Control.h"
#include <optional>

namespace glass::gui::controls {
namespace {
class ActionButton final : public Control {
public:
    ActionButton(HWND window, const SettingsTheme& theme, ButtonStyle style, bool dialog)
        : Control(window, theme), m_style(style), m_dialog(dialog) {}

    void Swatch(COLORREF value) {
        if (m_swatch != value) {
            m_swatch = value;
            Repaint();
        }
    }

private:
    ButtonStyle m_style;
    bool m_dialog;
    std::optional<COLORREF> m_swatch;
    void Changed(UINT) override {
        Animate(1, SendMessageW(window, BM_GETSTATE, 0, 0) & BST_PUSHED ? 1.f : 0.f, 90);
    }
    void Paint(HDC dc) const override {
        bool primary = m_style == ButtonStyle::Filled;
        bool enabled = IsWindowEnabled(window);
        COLORREF surface = m_dialog ? theme.Colors().Dialog : theme.Colors().Card;
        COLORREF fill = primary ? theme.Colors().Accent : surface;
        if (enabled) {
            auto ink = primary ? theme.Colors().OnAccent : theme.Colors().Accent;
            fill = Mix(fill, ink, .08f * motion[0].value);
            fill = Mix(fill, ink, .12f * motion[1].value);
        } else if (primary)
            fill = theme.Colors().DisabledContainer;
        RECT area = Bounds();
        SetDCBrushColor(dc, surface);
        FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        auto text = !enabled  ? theme.Colors().Disabled
                    : primary ? theme.Colors().OnAccent
                              : theme.Colors().Accent;
        theme.Round(dc, area, area.bottom / 2, fill,
                    primary || m_style == ButtonStyle::Text ? fill : theme.Colors().Border);
        wchar_t label[128]{};
        GetWindowTextW(window, label, std::size(label));
        if (m_swatch) {
            COLORREF swatch = *m_swatch;
            if (!enabled)
                swatch = Mix(swatch, theme.Colors().Card, .65f);
            theme.Round(dc, {theme.Scale(8), theme.Scale(8), theme.Scale(28), theme.Scale(28)},
                        theme.Scale(5), swatch, theme.Colors().Border);
            area.left = theme.Scale(30);
            theme.Text(dc, area, L"···", text, Font::BodyLarge, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            OffsetRect(&area, 0, static_cast<int>(theme.Scale(1) * motion[1].value));
            theme.Text(dc, area, label, text, Font::LabelLarge, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        Focus(dc);
    }
};
} // namespace
void SetButtonSwatch(HWND window, COLORREF color) {
    if (auto* button = dynamic_cast<ActionButton*>(Control::Find(window)))
        button->Swatch(color);
}
void AttachActionButton(HWND window, const SettingsTheme& theme, ButtonStyle style, bool dialog) {
    new ActionButton(window, theme, style, dialog);
}
} // namespace glass::gui::controls
