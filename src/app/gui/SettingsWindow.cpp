#include "SettingsWindow.h"
#include "AppSettings.h"
#include "EffectController.h"
#include "Resources.h"
#include "app/BundleResources.h"
#include "app/ExplorerSession.h"
#include "utils/Handle.h"
#include "utils/Logging.h"
#include <commctrl.h>
#include <commdlg.h>
#include <cwchar>
#include <cwctype>
#include <stdexcept>

namespace glass::gui {
namespace {
constexpr wchar_t Title[] = L"GlassDockbar 设置";

void Licenses(HWND owner) {
    std::wstring text;
    for (int id : {IDR_MINHOOK_LICENSE, IDR_GLASS_LICENSE}) {
        HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
        HGLOBAL loaded = resource ? LoadResource(nullptr, resource) : nullptr;
        const auto* bytes = static_cast<const char*>(loaded ? LockResource(loaded) : nullptr);
        int size = resource ? static_cast<int>(SizeofResource(nullptr, resource)) : 0;
        if (!bytes || !size)
            throw std::runtime_error("Bundled license not found");
        int count = MultiByteToWideChar(CP_UTF8, 0, bytes, size, nullptr, 0);
        auto offset = text.size();
        text.resize(offset + count);
        MultiByteToWideChar(CP_UTF8, 0, bytes, size, text.data() + offset, count);
        text += L"\r\n\r\n";
    }
    // Native multiline edit controls expect CRLF line endings.
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] == L'\n' && (!index || text[index - 1] != L'\r'))
            text.insert(index++, 1, L'\r');
    }
    DialogBoxParamW(
        GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_LICENSES), owner,
        [](HWND window, UINT message, WPARAM wParam, LPARAM lParam) -> INT_PTR {
            if (message == WM_INITDIALOG) {
                SetDlgItemTextW(window, IDC_LICENSE_TEXT, reinterpret_cast<const wchar_t*>(lParam));
                return TRUE;
            }
            if (message == WM_CLOSE ||
                (message == WM_COMMAND && (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL))) {
                EndDialog(window, 0);
                return TRUE;
            }
            return FALSE;
        },
        reinterpret_cast<LPARAM>(text.c_str()));
}

std::wstring Text(HWND window, int id) {
    wchar_t value[128]{};
    GetDlgItemTextW(window, id, value, std::size(value));
    return value;
}

void Error(HWND window, const std::exception& error) {
    const char* text = error.what();
    int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    std::wstring message(length ? length : 1, L'\0');
    if (length)
        MultiByteToWideChar(CP_UTF8, 0, text, -1, message.data(), length);
    MessageBoxW(window, message.c_str(), L"请检查设置", MB_OK | MB_ICONWARNING);
}

class SettingsWindow {
public:
    int Run() {
        auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_SETTINGS), nullptr,
                                      Procedure, reinterpret_cast<LPARAM>(this));
        if (result == -1)
            MessageBoxW(nullptr, ErrorText(HRESULT_FROM_WIN32(GetLastError())).c_str(), Title,
                        MB_OK | MB_ICONERROR);
        return result == -1 ? 1 : static_cast<int>(result);
    }

private:
    void Number(int id, double value) {
        wchar_t text[32]{};
        std::swprintf(text, std::size(text), L"%.6g", value);
        SetDlgItemTextW(m_window, id, text);
    }

    double Number(int id, double minimum, double maximum, const wchar_t* name) {
        auto text = Text(m_window, id);
        wchar_t* end = nullptr;
        double value = std::wcstod(text.c_str(), &end);
        if (end == text.c_str())
            Invalid(id, std::wstring(name) + L"需要填写数字。");
        while (std::iswspace(*end))
            ++end;
        if (*end || !std::isfinite(value) || value < minimum || value > maximum)
            Invalid(id, std::wstring(name) + L"的范围是 " + std::to_wstring(static_cast<int>(minimum)) +
                            L"–" + std::to_wstring(static_cast<int>(maximum)) + L"。");
        return value;
    }

    [[noreturn]] void Invalid(int id, const std::wstring& message) {
        SetFocus(GetDlgItem(m_window, id));
        SendDlgItemMessageW(m_window, id, EM_SETSEL, 0, -1);
        int length = WideCharToMultiByte(CP_UTF8, 0, message.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string text(length, '\0');
        WideCharToMultiByte(CP_UTF8, 0, message.c_str(), -1, text.data(), length, nullptr, nullptr);
        throw std::runtime_error(text.c_str());
    }

    void Color(int id, std::uint32_t color) {
        wchar_t text[8]{};
        std::swprintf(text, std::size(text), L"#%06X", static_cast<unsigned>(color));
        SetDlgItemTextW(m_window, id, text);
    }

    std::uint32_t Color(int id) {
        auto text = Text(m_window, id);
        if (text.size() != 7 || text.front() != L'#' ||
            text.find_first_not_of(L"0123456789abcdefABCDEF", 1) != std::wstring::npos)
            Invalid(id, L"颜色需要填写为 #RRGGBB，例如 #202028。");
        return std::stoul(text.substr(1), nullptr, 16);
    }

    void PickColor(int id) {
        auto value = Color(id);
        CHOOSECOLORW chooser{};
        chooser.lStructSize = sizeof(chooser);
        chooser.hwndOwner = m_window;
        chooser.rgbResult = RGB((value >> 16) & 255, (value >> 8) & 255, value & 255);
        chooser.lpCustColors = m_colors;
        chooser.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (ChooseColorW(&chooser))
            Color(id, (GetRValue(chooser.rgbResult) << 16) | (GetGValue(chooser.rgbResult) << 8) |
                          GetBValue(chooser.rgbResult));
    }

    void AutoColor() {
        bool custom = IsDlgButtonChecked(m_window, IDC_AUTO_COLOR) != BST_CHECKED;
        EnableWindow(GetDlgItem(m_window, IDC_MASK_COLOR), custom);
        EnableWindow(GetDlgItem(m_window, IDC_MASK_PICK), custom);
    }

    void Show(const AppSettings& settings) {
        m_loading = true;
        Number(IDC_CORNER, settings.dock.cornerRadius);
        Number(IDC_BOTTOM_GAP, settings.dock.bottomGap);
        Number(IDC_LIFT, settings.dock.lift);
        Number(IDC_PADDING, settings.dock.padding);
        Number(IDC_WINDOW_GAP, settings.desktop.gap);
        Number(IDC_TINT_OPACITY, settings.dock.tintOpacity * 100);
        Number(IDC_MASK_OPACITY, settings.glass.maskOpacity * 100);
        Color(IDC_TINT_COLOR, settings.dock.tintColor);
        bool automatic = settings.glass.maskColor == GlassSettings::AutoColor;
        Color(IDC_MASK_COLOR, automatic ? 0xFFFFFF : settings.glass.maskColor);
        CheckDlgButton(m_window, IDC_AUTO_COLOR, automatic ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(m_window, IDC_EXPLORER, settings.explorerGlass ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(m_window, IDC_MENUS, settings.contextMenuGlass ? BST_CHECKED : BST_UNCHECKED);
        int mode = settings.desktop.mode == window::MaximizeMode::CoverDock     ? 1
                   : settings.desktop.mode == window::MaximizeMode::OverlayDock ? 2
                                                                                : 0;
        SendDlgItemMessageW(m_window, IDC_MAXIMIZE, CB_SETCURSEL, mode, 0);
        AutoColor();
        m_loading = false;
    }

    AppSettings Read() {
        AppSettings settings;
        settings.dock.cornerRadius = Number(IDC_CORNER, 0, 48, L"圆角半径");
        settings.dock.bottomGap = Number(IDC_BOTTOM_GAP, 0, 16, L"底部间距");
        settings.dock.lift = Number(IDC_LIFT, 0, 48, L"任务栏上移");
        settings.dock.padding = Number(IDC_PADDING, 0, 32, L"左右留白");
        settings.desktop.gap = Number(IDC_WINDOW_GAP, 0, 64, L"最大化窗口间距");
        settings.dock.tintOpacity = Number(IDC_TINT_OPACITY, 0, 100, L"回退颜色浓度") / 100;
        settings.glass.maskOpacity =
            static_cast<float>(Number(IDC_MASK_OPACITY, 0, 100, L"颜色遮罩浓度") / 100);
        settings.dock.tintColor = Color(IDC_TINT_COLOR);
        settings.glass.maskColor = IsDlgButtonChecked(m_window, IDC_AUTO_COLOR) == BST_CHECKED
                                       ? GlassSettings::AutoColor
                                       : Color(IDC_MASK_COLOR);
        settings.explorerGlass = IsDlgButtonChecked(m_window, IDC_EXPLORER) == BST_CHECKED;
        settings.contextMenuGlass = IsDlgButtonChecked(m_window, IDC_MENUS) == BST_CHECKED;
        auto mode = SendDlgItemMessageW(m_window, IDC_MAXIMIZE, CB_GETCURSEL, 0, 0);
        settings.desktop.mode = mode == 1   ? window::MaximizeMode::CoverDock
                                : mode == 2 ? window::MaximizeMode::OverlayDock
                                            : window::MaximizeMode::AboveDock;
        return settings;
    }

    void Status() {
        std::wstring text = EffectController::IsRunning() ? L"效果运行中" : L"效果已停用";
        if (m_dirty)
            text += L" · 配置有未保存的修改";
        if (Text(m_window, IDC_STATUS) != text)
            SetDlgItemTextW(m_window, IDC_STATUS, text.c_str());
    }

    void Save() {
        SaveSettings(m_path, Read());
        m_dirty = false;
        Status();
    }

    void Busy(bool busy) {
        for (int id = IDC_CORNER; id <= IDC_LICENSES; ++id)
            EnableWindow(GetDlgItem(m_window, id), !busy);
        if (!busy)
            AutoColor();
        SetTimer(m_window, 1, busy ? 100 : 1000, nullptr);
    }

    void Command(int id, int notification) {
        if (m_loading || m_controller.Busy())
            return;
        switch (id) {
        case IDC_LICENSES:
            Licenses(m_window);
            return;
        case IDC_SAVE:
            Save();
            MessageBoxW(m_window, L"配置已保存。点击“应用并启用”使新配置生效。", Title,
                        MB_OK | MB_ICONINFORMATION);
            return;
        case IDC_APPLY:
            Save();
            m_controller.Begin(EffectController::Action::Apply);
            Busy(true);
            SetDlgItemTextW(m_window, IDC_STATUS, L"正在应用配置，请稍候…");
            return;
        case IDC_DISABLE:
            m_controller.Begin(EffectController::Action::Disable);
            Busy(true);
            SetDlgItemTextW(m_window, IDC_STATUS, L"正在恢复系统外观，请稍候…");
            return;
        case IDC_DEFAULTS:
            Show({});
            m_dirty = true;
            break;
        case IDC_MASK_PICK:
            PickColor(IDC_MASK_COLOR);
            return;
        case IDC_TINT_PICK:
            PickColor(IDC_TINT_COLOR);
            return;
        case IDC_AUTO_COLOR:
            AutoColor();
            m_dirty = true;
            break;
        default:
            if (notification == EN_CHANGE || notification == CBN_SELCHANGE ||
                ((id == IDC_EXPLORER || id == IDC_MENUS) && notification == BN_CLICKED))
                m_dirty = true;
        }
        Status();
    }

    void Close() {
        if (m_controller.Busy()) {
            MessageBoxW(m_window, L"请等待当前操作完成后再关闭设置窗口。", Title, MB_OK | MB_ICONINFORMATION);
            return;
        }
        if (m_dirty) {
            int answer =
                MessageBoxW(m_window, L"关闭前保存修改的配置吗？", Title, MB_YESNOCANCEL | MB_ICONQUESTION);
            if (answer == IDCANCEL)
                return;
            if (answer == IDYES)
                Save();
        }
        EndDialog(m_window, 0);
    }

    void Initialize(HWND window) {
        m_window = window;
        for (const auto* name : {L"在 Dock 上方保留空间", L"最大化窗口覆盖 Dock", L"Dock 叠加在窗口上方"})
            SendDlgItemMessageW(window, IDC_MAXIMIZE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
        for (int id : {IDC_CORNER, IDC_BOTTOM_GAP, IDC_LIFT, IDC_PADDING, IDC_WINDOW_GAP, IDC_TINT_OPACITY,
                       IDC_MASK_OPACITY})
            SendDlgItemMessageW(window, id, EM_SETLIMITTEXT, 32, 0);
        SendDlgItemMessageW(window, IDC_MASK_COLOR, EM_SETLIMITTEXT, 7, 0);
        SendDlgItemMessageW(window, IDC_TINT_COLOR, EM_SETLIMITTEXT, 7, 0);
        Show({});
        try {
            Show(LoadSettings(m_path));
        } catch (const std::exception& error) {
            Error(window, error);
        }
        Status();
        SetTimer(window, 1, 1000, nullptr);
    }

    static INT_PTR CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) noexcept {
        auto* self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(window, DWLP_USER));
        try {
            if (message == WM_INITDIALOG) {
                self = reinterpret_cast<SettingsWindow*>(lParam);
                SetWindowLongPtrW(window, DWLP_USER, lParam);
                self->Initialize(window);
                return TRUE;
            }
            if (!self)
                return FALSE;
            switch (message) {
            case WM_COMMAND:
                if (LOWORD(wParam) == IDCANCEL)
                    self->Close();
                else
                    self->Command(LOWORD(wParam), HIWORD(wParam));
                return TRUE;
            case WM_TIMER:
                if (auto result = self->m_controller.Poll()) {
                    self->Busy(false);
                    self->Status();
                    MessageBoxW(window, result->message.c_str(), Title,
                                MB_OK | (result->success ? MB_ICONINFORMATION : MB_ICONWARNING));
                } else if (!self->m_controller.Busy())
                    self->Status();
                return TRUE;
            case WM_CLOSE:
                self->Close();
                return TRUE;
            }
        } catch (const std::exception& error) {
            Error(window, error);
            if (message == WM_INITDIALOG)
                EndDialog(window, 1);
        } catch (...) {
            MessageBoxW(window, L"设置窗口遇到错误，请重试。", Title, MB_OK | MB_ICONERROR);
        }
        return FALSE;
    }

    HWND m_window = nullptr;
    std::filesystem::path m_path = ExecutableDirectory() / L"GlassDockbar.ini";
    EffectController m_controller{ExecutableDirectory()};
    COLORREF m_colors[16]{};
    bool m_loading = false, m_dirty = false;
};

}

int RunSettingsWindow() {
    Handle instance(CreateMutexW(nullptr, FALSE, SessionObjectName(L"Settings").c_str()));
    if (!instance)
        return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND window = FindWindowW(L"#32770", Title);
        if (window) {
            ShowWindow(window, SW_RESTORE);
            SetForegroundWindow(window);
        }
        return 0;
    }
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    return SettingsWindow{}.Run();
}

}
