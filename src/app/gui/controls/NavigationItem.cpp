#include "Control.h"

namespace glass::gui::controls {
namespace {
class NavigationItem final : public Control {
public:
    NavigationItem(HWND window, const SettingsTheme& theme, NavigationIcon icon)
        : Control(window, theme), m_icon(icon) {}
    void Select(bool next) {
        SendMessageW(window, BM_SETCHECK, next ? BST_CHECKED : BST_UNCHECKED, 0);
        Animate(2, next ? 1.f : 0.f, next ? 160 : 0, true);
        // Only the selected item animates in; deselection is immediate and exclusive.
        Repaint();
    }

private:
    NavigationIcon m_icon;
    void Paint(HDC dc) const override {
        bool selected = SendMessageW(window, BM_GETCHECK, 0, 0) == BST_CHECKED;
        RECT area = Bounds();
        SetDCBrushColor(dc, theme.Colors().Sidebar);
        FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        auto fill = selected ? Mix(theme.Colors().Sidebar, theme.Colors().Selected, motion[2].value)
                             : Mix(theme.Colors().Sidebar, theme.Colors().Hover, motion[0].value);
        auto text = selected ? Mix(theme.Colors().Text, theme.Colors().OnSelected, motion[2].value)
                             : theme.Colors().Text;
        theme.Round(dc, area, theme.Scale(8), fill, fill);
        if (selected) {
            // Opacity varies continuously. The old six-pixel, integer-rounded growth visibly stepped.
            auto indicator = Mix(fill, theme.Colors().Accent, motion[2].value);
            theme.Round(dc, {theme.Scale(3), theme.Scale(10), theme.Scale(6), area.bottom - theme.Scale(10)},
                        theme.Scale(2), indicator, indicator);
        }
        auto icon = m_icon;
        RECT mark{theme.Scale(17), theme.Scale(14), theme.Scale(33), theme.Scale(30)};
        theme.Round(dc, mark, theme.Scale(icon == NavigationIcon::About ? 8 : 3), fill, text);
        if (icon == NavigationIcon::Effects)
            theme.Round(dc, {theme.Scale(22), theme.Scale(19), theme.Scale(36), theme.Scale(32)},
                        theme.Scale(3), fill, text);
        else if (icon == NavigationIcon::Layout)
            theme.Round(dc, {theme.Scale(20), theme.Scale(23), theme.Scale(30), theme.Scale(26)},
                        theme.Scale(1), text, text);
        else
            theme.Text(dc, mark, L"i", text, Font::BodyMedium, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        wchar_t label[80]{};
        GetWindowTextW(window, label, std::size(label));
        area.left += theme.Scale(46);
        theme.Text(dc, area, label, text, Font::LabelLarge);
        Focus(dc);
    }
};
} // namespace
void AttachNavigationItem(HWND window, const SettingsTheme& theme, NavigationIcon icon) {
    new NavigationItem(window, theme, icon);
}
void SelectNavigationItem(HWND window, bool selected) {
    static_cast<NavigationItem*>(Control::Find(window))->Select(selected);
}
} // namespace glass::gui::controls
