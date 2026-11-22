#include "ComboPopup.h"
#include "Control.h"
#include <objidl.h>

#include <gdiplus.h>

namespace glass::gui::controls {
namespace {
class ComboBox final : public Control {
public:
    ComboBox(HWND window, const SettingsTheme& theme) : Control(window, theme), m_popup(window, theme) {}
    void DrawItem(const DRAWITEMSTRUCT& item) {
        if (item.itemState & ODS_COMBOBOXEDIT) {
            Repaint();
            Render(item.hDC);
            return;
        }
        FillRect(item.hDC, &item.rcItem, theme.Brush());
        if (item.itemID == static_cast<UINT>(-1))
            return;
        auto text = Label(item.itemID);
        RECT area = item.rcItem;
        area.left += theme.Scale(12);
        theme.Text(item.hDC, area, text, theme.Colors().Text, Font::BodyLarge,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

private:
    ComboPopup m_popup;
    std::wstring Label(LRESULT index) const {
        LRESULT size = SendMessageW(window, CB_GETLBTEXTLEN, index, 0);
        if (size < 0)
            return {};
        std::wstring value(size + 1, L'\0');
        SendMessageW(window, CB_GETLBTEXT, index, reinterpret_cast<LPARAM>(value.data()));
        value.resize(size);
        return value;
    }
    bool Message(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result) override {
        if (message == ComboPopupChanged) {
            Animate(2, m_popup.IsOpen() ? 1.f : 0.f, 160, true);
            Repaint();
            return true;
        }
        return m_popup.Handle(message, wParam, lParam, result);
    }
    void Changed(UINT) override {
        Repaint();
    }
    void Paint(HDC dc) const override {
        RECT area = Bounds();
        auto background = reinterpret_cast<HBRUSH>(SendMessageW(GetParent(window), WM_CTLCOLORSTATIC,
                                                                reinterpret_cast<WPARAM>(dc),
                                                                reinterpret_cast<LPARAM>(window)));
        FillRect(dc, &area, background ? background : theme.Brush());
        auto color = IsWindowEnabled(window) ? theme.Colors().Text : theme.Colors().Disabled;
        bool keyboardFocus =
            GetFocus() == window && !(SendMessageW(window, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);
        auto fill = Mix(theme.Colors().Field, theme.Colors().Hover, motion[0].value);
        theme.Round(dc, area, theme.Scale(9), fill, keyboardFocus ? theme.Colors().Outline : fill);
        auto label = Label(SendMessageW(window, CB_GETCURSEL, 0, 0));
        area.left += theme.Scale(13);
        area.right -= theme.Scale(34);
        theme.Text(dc, area, label, color, Font::BodyLarge,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        Gdiplus::Graphics graphics(dc);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        graphics.TranslateTransform(float(Bounds().right - theme.Scale(19)), float(Bounds().bottom) / 2);
        graphics.RotateTransform(180 * motion[2].value);
        Gdiplus::Pen pen(Gdiplus::Color(255, GetRValue(theme.Colors().Muted), GetGValue(theme.Colors().Muted),
                                        GetBValue(theme.Colors().Muted)),
                         1.5f * theme.Scale(96) / 96);
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        float size = float(theme.Scale(4));
        Gdiplus::PointF points[]{{-size, -size / 2}, {0, size / 2}, {size, -size / 2}};
        graphics.DrawLines(&pen, points, 3);
    }
};
}
void AttachComboBox(HWND window, const SettingsTheme& theme) {
    new ComboBox(window, theme);
}
bool DrawComboItem(const DRAWITEMSTRUCT& item) {
    if (item.CtlType != ODT_COMBOBOX)
        return false;
    if (auto* combo = dynamic_cast<ComboBox*>(Control::Find(item.hwndItem))) {
        combo->DrawItem(item);
        return true;
    }
    return false;
}
}
