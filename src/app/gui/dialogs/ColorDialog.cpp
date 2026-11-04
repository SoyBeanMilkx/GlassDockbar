#include "ColorDialog.h"
#include "ModalDialog.h"
#include "Resources.h"
#include "controls/ColorSpectrum.h"
#include "controls/Controls.h"
#include <cwchar>
#include <string>

namespace glass::gui {
namespace {
class ColorDialog final : public ModalDialog {
public:
    explicit ColorDialog(COLORREF initial) : m_initial(initial), m_color(controls::Hsv::FromColor(initial)) {}
    COLORREF Color() const {
        return m_color.Color();
    }

private:
    COLORREF m_initial;
    controls::Hsv m_color;
    RECT m_row{};
    bool m_updating = false, m_valid = true;
    void Create() override {
        auto plane = Add(L"STATIC", L"饱和度与亮度", IDC_COLOR_SPECTRUM, SS_NOTIFY);
        controls::AttachColorSpectrum(plane, theme);
        auto hue = Add(L"STATIC", L"色相", IDC_COLOR_HUE, SS_NOTIFY);
        controls::AttachColorSpectrum(hue, theme, true);
        auto hex = Add(L"EDIT", L"", IDC_COLOR_HEX, ES_AUTOHSCROLL | ES_UPPERCASE);
        controls::AttachInput(hex, theme);
        SendMessageW(hex, EM_SETLIMITTEXT, 7, 0);
        Button(L"重置", IDC_COLOR_RESET);
        Button(L"取消", IDCANCEL);
        Button(L"使用颜色", IDOK, true);
        Sync(true);
    }
    void Layout() override {
        auto area = Bounds();
        int pad = theme.Scale(24), gap = theme.Scale(16);
        int planeBottom = area.bottom - theme.Scale(240);
        Place(IDC_COLOR_SPECTRUM,
              {pad - theme.Scale(8), theme.Scale(88), area.right - pad + theme.Scale(8), planeBottom});
        Place(IDC_COLOR_HUE, {pad - theme.Scale(8), planeBottom + gap, area.right - pad + theme.Scale(8),
                              planeBottom + theme.Scale(52)});
        m_row = {pad, planeBottom + theme.Scale(72), area.right - pad, planeBottom + theme.Scale(144)};
        Place(IDC_COLOR_HEX, {pad + theme.Scale(184), m_row.top + theme.Scale(38), m_row.right - gap,
                              m_row.top + theme.Scale(62)});
        int bottom = area.bottom - pad, top = bottom - theme.Scale(40);
        Place(IDC_COLOR_RESET, {pad, top, pad + theme.Scale(64), bottom});
        Place(IDCANCEL,
              {area.right - pad - theme.Scale(192), top, area.right - pad - theme.Scale(112), bottom});
        Place(IDOK, {area.right - pad - theme.Scale(104), top, area.right - pad, bottom});
    }
    void Sync(bool hex) {
        m_updating = true;
        controls::SetSpectrumColor(GetDlgItem(window, IDC_COLOR_SPECTRUM), m_color);
        controls::SetSpectrumColor(GetDlgItem(window, IDC_COLOR_HUE), m_color);
        if (hex) {
            auto color = Color();
            wchar_t value[8]{};
            std::swprintf(value, std::size(value), L"#%02X%02X%02X", GetRValue(color), GetGValue(color),
                          GetBValue(color));
            SetDlgItemTextW(window, IDC_COLOR_HEX, value);
            m_valid = true;
        }
        EnableWindow(GetDlgItem(window, IDOK), m_valid);
        InvalidateRect(window, nullptr, FALSE);
        m_updating = false;
    }
    void Command(int id, int notification) override {
        if (m_updating)
            return;
        if (id == IDC_COLOR_SPECTRUM || id == IDC_COLOR_HUE) {
            m_color = controls::SpectrumColor(GetDlgItem(window, id));
            Sync(true);
        } else if (id == IDC_COLOR_RESET) {
            m_color = controls::Hsv::FromColor(m_initial);
            Sync(true);
        } else if (id == IDC_COLOR_HEX && notification == EN_CHANGE) {
            wchar_t buffer[16]{};
            GetDlgItemTextW(window, id, buffer, std::size(buffer));
            std::wstring value = buffer;
            if (!value.empty() && value.front() == L'#')
                value.erase(0, 1);
            m_valid =
                value.size() == 6 && value.find_first_not_of(L"0123456789abcdefABCDEF") == std::wstring::npos;
            if (m_valid) {
                auto rgb = std::stoul(value, nullptr, 16);
                auto next = controls::Hsv::FromColor(RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255));
                if (!next.saturation)
                    next.hue = m_color.hue;
                m_color = next;
            }
            Sync(false);
        } else if (id != IDOK || m_valid)
            ModalDialog::Command(id, notification);
    }
    void Paint(HDC dc) override {
        theme.Text(dc, Rect(24, 24, 384, 32), L"选择颜色", theme.Colors().Text, Font::HeadlineSmall);
        theme.Text(dc, Rect(24, 64, 384, 20), L"拖动色板选择，或输入 HEX 色值", theme.Colors().Muted,
                   Font::BodyMedium);
        auto label = m_row;
        label.bottom = label.top + theme.Scale(20);
        theme.Text(dc, label, L"原色", theme.Colors().Muted, Font::LabelMedium);
        OffsetRect(&label, theme.Scale(80), 0);
        theme.Text(dc, label, L"新色", theme.Colors().Muted, Font::LabelMedium);
        OffsetRect(&label, theme.Scale(88), 0);
        theme.Text(dc, label, L"HEX", theme.Colors().Muted, Font::LabelMedium);
        auto swatch = m_row;
        swatch.top += theme.Scale(28);
        swatch.right = swatch.left + theme.Scale(64);
        theme.Round(dc, swatch, theme.Scale(12), m_initial, m_initial);
        OffsetRect(&swatch, theme.Scale(80), 0);
        theme.Round(dc, swatch, theme.Scale(12), Color(), Color());
        RECT field{m_row.left + theme.Scale(168), swatch.top, m_row.right, m_row.bottom};
        theme.Round(dc, field, theme.Scale(12), theme.Colors().Card,
                    m_valid ? theme.Colors().Card : theme.Colors().Danger);
        if (!m_valid) {
            RECT error{m_row.left, m_row.bottom + theme.Scale(8), m_row.right,
                       m_row.bottom + theme.Scale(28)};
            theme.Text(dc, error, L"请输入六位色值，例如 #276A49", theme.Colors().Danger, Font::BodySmall);
        }
    }
};
}
std::optional<COLORREF> PickColor(HWND owner, COLORREF initial) {
    ColorDialog dialog(initial);
    return dialog.Run(owner, L"选择颜色", 432, 548) == IDOK ? std::optional(dialog.Color()) : std::nullopt;
}
}
