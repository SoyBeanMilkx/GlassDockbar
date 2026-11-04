#include "Control.h"

namespace glass::gui::controls {
namespace {
class LinkButton final : public Control {
public:
    using Control::Control;

private:
    bool Message(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result) override {
        if (message == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT) {
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            result = TRUE;
            return true;
        }
        if (message == WM_GETDLGCODE && lParam && reinterpret_cast<MSG*>(lParam)->wParam == VK_RETURN) {
            result = DefSubclassProc(window, message, wParam, lParam) | DLGC_WANTMESSAGE;
            return true;
        }
        if (message == WM_KEYDOWN && wParam == VK_RETURN) {
            if (!(lParam & (1LL << 30)))
                SendMessageW(window, BM_CLICK, 0, 0);
            return true;
        }
        return message == WM_CHAR && wParam == L'\r';
    }
    void Paint(HDC dc) const override {
        RECT area = Bounds();
        auto brush = reinterpret_cast<HBRUSH>(SendMessageW(GetParent(window), WM_CTLCOLORSTATIC,
                                                           reinterpret_cast<WPARAM>(dc),
                                                           reinterpret_cast<LPARAM>(window)));
        FillRect(dc, &area, brush ? brush : theme.Brush());
        wchar_t label[128]{};
        GetWindowTextW(window, label, std::size(label));
        auto color = IsWindowEnabled(window)
                         ? Mix(theme.Colors().Accent, theme.Colors().Text, .22f * motion[0].value)
                         : theme.Colors().Disabled;
        theme.Text(dc, area, label, color, Font::BodyMedium);
        Focus(dc);
    }
};
}
void AttachLinkButton(HWND window, const SettingsTheme& theme) {
    new LinkButton(window, theme);
}
}
