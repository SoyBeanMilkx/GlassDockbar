#include "Control.h"
#include <string>

namespace glass::gui::controls {
namespace {
class Label final : public Control {
public:
    Label(HWND window, const SettingsTheme& theme) : Control(window, theme, true, false) {}

private:
    void Paint(HDC dc) const override {
        RECT area = Bounds();
        auto brush = reinterpret_cast<HBRUSH>(SendMessageW(GetParent(window), WM_CTLCOLORSTATIC,
                                                           reinterpret_cast<WPARAM>(dc),
                                                           reinterpret_cast<LPARAM>(window)));
        FillRect(dc, &area, brush ? brush : theme.Brush());
        std::wstring text(GetWindowTextLengthW(window) + 1, L'\0');
        text.resize(GetWindowTextW(window, text.data(), static_cast<int>(text.size())));
        DWORD style = GetWindowLongPtrW(window, GWL_STYLE);
        UINT alignment = style & SS_CENTERIMAGE ? DT_VCENTER | DT_SINGLELINE : DT_WORDBREAK;
        if ((style & SS_TYPEMASK) == SS_CENTER)
            alignment |= DT_CENTER;
        if (style & SS_ENDELLIPSIS)
            alignment = (alignment & ~DT_WORDBREAK) | DT_SINGLELINE | DT_END_ELLIPSIS;
        auto font = reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0));
        theme.Text(dc, area, text, GetTextColor(dc), theme.FontRole(font), alignment);
    }
};
}
void AttachLabel(HWND window, const SettingsTheme& theme) {
    new Label(window, theme);
}
}
