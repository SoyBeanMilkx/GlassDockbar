#include "SettingsWindow.h"
#include "AppSettings.h"
#include "EffectController.h"
#include "Resources.h"
#include "SettingsFields.h"
#include "SettingsView.h"
#include "app/EffectProcess.h"
#include "app/ExplorerSession.h"
#include "app/Startup.h"
#include "app/diag/Service.h"
#include "controls/Controls.h"
#include "controls/Events.h"
#include "diag/Log.h"
#include "dialogs/ColorDialog.h"
#include "dialogs/LicenseDialog.h"
#include "preview/GlassPreview.h"
#include "theme/WallpaperTheme.h"
#include "utils/Error.h"
#include "utils/Handle.h"
#include <commctrl.h>
#include <cwchar>
#include <cwctype>
#include <dwmapi.h>
#include <future>
#include <shellapi.h>
#include <stdexcept>

namespace glass::gui {
namespace {
constexpr wchar_t Title[] = L"GlassDock";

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
    void RefreshStartup() {
        using enum startup::Registration;
        auto status = startup::Read(m_executable, m_registration);
        HWND toggle = m_view.Find(IDC_STARTUP);
        EnableWindow(toggle, status == ERROR_SUCCESS);
        SendMessageW(toggle, BM_SETCHECK, m_registration == Missing ? BST_UNCHECKED : BST_CHECKED, 0);
        std::wstring hint = L"登录时在后台启用已保存的效果";
        if (status != ERROR_SUCCESS)
            hint = L"无法读取启动项 " + ErrorText(HRESULT_FROM_WIN32(status));
        else if (m_registration == DisabledByWindows)
            hint = L"已登记，Windows 已禁用此启动项";
        else if (m_registration == OtherCommand)
            hint = L"已有其他启动命令，可改用当前程序";
        else if (m_registration == Current)
            hint = L"已登记，登录时按系统启动设置运行";
        SetWindowTextW(m_view.Find(IDC_STARTUP + HintOffset), hint.c_str());
        SetWindowTextW(m_view.Find(IDC_STARTUP_ACTION),
                       m_registration == OtherCommand ? L"使用当前路径" : L"系统启动设置");
    }

    void ChangeStartup(int id) {
        if (id == IDC_STARTUP_ACTION && m_registration != startup::Registration::OtherCommand) {
            if (reinterpret_cast<INT_PTR>(ShellExecuteW(m_window, L"open", L"ms-settings:startupapps",
                                                        nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
                m_view.Notice(L"无法打开 Windows 启动设置", true);
            return;
        }
        bool enabled = id == IDC_STARTUP_ACTION ||
                       SendMessageW(m_view.Find(IDC_STARTUP), BM_GETCHECK, 0, 0) == BST_CHECKED;
        auto status = startup::SetEnabled(m_executable, enabled);
        diag::Write(status ? diag::Level::Error : diag::Level::Info, "startup",
                    enabled ? "registration.set" : "registration.remove", diag::Code::Win32(status));
        RefreshStartup();
        if (status == ERROR_FILENAME_EXCED_RANGE)
            m_view.Notice(L"启动路径过长，请将程序移到较短的路径后重试", true);
        else if (status != ERROR_SUCCESS)
            m_view.Notice(L"无法更改登录启动项 " + ErrorText(HRESULT_FROM_WIN32(status)), true);
    }

    void PickColor(int id) {
        auto value = m_view.Color(id);
        if (auto chosen =
                gui::PickColor(m_window, RGB((value >> 16) & 255, (value >> 8) & 255, value & 255))) {
            m_view.SetColor(id, (GetRValue(*chosen) << 16) | (GetGValue(*chosen) << 8) | GetBValue(*chosen));
            Status();
        }
    }

    void Status() {
        m_view.Status(ReadEffectState(), m_view.Dirty(), m_pending, m_controller.Busy());
        bool detailed = diag::DetailedMode();
        if (m_detailed != detailed) {
            m_detailed = detailed;
            SetWindowTextW(m_view.Find(IDC_DIAG_DETAIL), detailed ? L"停止详细记录" : L"详细记录 5 分钟");
        }
        auto exportButton = m_view.Find(IDC_DIAG_EXPORT);
        if (IsWindowEnabled(exportButton) != !m_report.valid())
            EnableWindow(exportButton, !m_report.valid());
    }

    AppSettings Save() {
        auto settings = m_view.Read();
        SaveSettings(m_path, settings);
        m_view.MarkSaved();
        m_pending = true;
        Status();
        return settings;
    }

    void Busy(bool busy) {
        SetTimer(m_window, 1, busy ? 100 : 1000, nullptr);
        Status();
    }

    void Command(int id, int notification) {
        if (m_loading || m_view.Loading())
            return;
        if (notification == EN_KILLFOCUS)
            m_view.Normalize(id);
        if (id >= IDC_NAV_EFFECTS && id <= IDC_NAV_ABOUT) {
            if (id == IDC_NAV_LAYOUT)
                RefreshStartup();
            m_view.SelectPage(id - IDC_NAV_EFFECTS);
            return;
        }
        if (id == IDC_STARTUP || id == IDC_STARTUP_ACTION) {
            if (notification == BN_CLICKED)
                ChangeStartup(id);
            return;
        }
        if (id == IDC_DETAILS) {
            TaskDialog(m_window, nullptr, Title, L"操作详情", m_view.Details().c_str(), TDCBF_CLOSE_BUTTON,
                       TD_INFORMATION_ICON, nullptr);
            return;
        }
        if (id == IDC_AUTHOR) {
            if (notification == BN_CLICKED &&
                reinterpret_cast<INT_PTR>(ShellExecuteW(m_window, L"open", L"https://yuuki.cool/", nullptr,
                                                        nullptr, SW_SHOWNORMAL)) <= 32)
                m_view.Notice(L"无法打开网站，请检查默认浏览器设置", true);
            return;
        }
        if (m_controller.Busy())
            return;
        if (id == IDC_PREVIEW_TARGET && notification == CBN_SELCHANGE) {
            m_loading = true;
            try {
                m_view.Changed(id);
            } catch (...) {
                m_loading = false;
                throw;
            }
            m_loading = false;
            return;
        }
        switch (id) {
        case IDC_DIAG_DETAIL: {
            auto hr = diag::DetailedMode(!diag::DetailedMode());
            m_view.Notice(FAILED(hr) ? L"无法更改诊断模式，请检查程序目录写入权限"
                                     : L"诊断模式已更新，详细记录最多持续 5 分钟",
                          FAILED(hr));
            Status();
            return;
        }
        case IDC_DIAG_EXPORT:
            if (!m_report.valid()) {
                m_report = std::async(std::launch::async, [] { return diag::ExportReport(); });
                m_view.Notice(L"正在整理诊断包…");
                Status();
            }
            return;
        case IDC_LICENSES:
            ShowLicenses(m_window);
            return;
        case IDC_SAVE:
            if (!m_view.Dirty())
                return;
            Save();
            m_view.Notice(L"配置已保存。应用后即可生效");
            return;
        case IDC_APPLY: {
            auto settings = Save();
            m_applying = true;
            m_controller.Begin(settings.HasEffects() ? EffectController::Action::Apply
                                                     : EffectController::Action::Disable);
            Busy(true);
            m_view.Notice(L"正在应用配置，稍等片刻…");
            return;
        }
        case IDC_DISABLE:
            m_applying = false;
            m_controller.Begin(EffectController::Action::Disable);
            Busy(true);
            m_view.Notice(L"正在恢复系统原有外观…");
            return;
        case IDC_DEFAULTS:
            m_view.Show({});
            break;
        case IDC_MASK_PICK:
            PickColor(IDC_MASK_COLOR);
            return;
        case IDC_TINT_PICK:
            PickColor(IDC_TINT_COLOR);
            return;
        default:
            if (!Binding(id) ||
                (notification != EN_CHANGE && notification != CBN_SELCHANGE && notification != BN_CLICKED))
                return;
            break;
        }
        m_view.Changed(id);
        Status();
    }

    void Close() {
        if (m_report.valid()) {
            m_view.Notice(L"正在导出诊断包，完成后即可关闭窗口");
            return;
        }
        if (m_controller.Busy()) {
            m_view.Notice(L"当前操作尚未完成，完成后即可关闭窗口");
            return;
        }
        if (m_view.Dirty()) {
            const TASKDIALOG_BUTTON buttons[]{
                {IDYES, L"保存并关闭"}, {IDNO, L"放弃修改"}, {IDCANCEL, L"继续编辑"}};
            TASKDIALOGCONFIG dialog{};
            dialog.cbSize = sizeof(dialog);
            dialog.hwndParent = m_window;
            dialog.pszWindowTitle = Title;
            dialog.pszMainInstruction = L"保存这次调整吗？";
            dialog.pszContent = L"保存配置后，可以稍后再应用到桌面";
            dialog.cButtons = std::size(buttons);
            dialog.pButtons = buttons;
            dialog.nDefaultButton = IDCANCEL;
            dialog.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
            int answer = IDCANCEL;
            TaskDialogIndirect(&dialog, &answer, nullptr, nullptr);
            if (answer == IDCANCEL)
                return;
            if (answer == IDYES)
                Save();
        }
        EndDialog(m_window, 0);
    }

    void Recover(const EffectController::Result& result) {
        if (result.recovery == EffectController::Recovery::None)
            return;
        bool elevated = result.recovery == EffectController::Recovery::Elevate;
        const TASKDIALOG_BUTTON buttons[]{{IDRETRY, elevated ? L"授权并重试更新" : L"重启占用进程并更新"},
                                          {IDCANCEL, L"暂不更新"}};
        std::wstring content =
            result.message +
            L"\n\n请先保存工作并完成文件复制或移动。相关进程会被关闭，未响应的进程将被强制结束。"
            L"更新后将恢复进程并启用效果，任务栏可能短暂消失";
        TASKDIALOGCONFIG dialog{};
        dialog.cbSize = sizeof(dialog);
        dialog.hwndParent = m_window;
        dialog.pszWindowTitle = Title;
        dialog.pszMainInstruction = elevated ? L"需要管理员权限来完成更新" : L"重启占用进程以更新效果";
        dialog.pszContent = content.c_str();
        dialog.cButtons = std::size(buttons);
        dialog.pButtons = buttons;
        dialog.nDefaultButton = IDCANCEL;
        dialog.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
        dialog.lpCallbackData = elevated;
        dialog.pfCallback = [](HWND window, UINT message, WPARAM, LPARAM, LONG_PTR elevation) -> HRESULT {
            if (message == TDN_CREATED && elevation)
                SendMessageW(window, TDM_SET_BUTTON_ELEVATION_REQUIRED_STATE, IDRETRY, TRUE);
            return S_OK;
        };
        int answer = IDCANCEL;
        TaskDialogIndirect(&dialog, &answer, nullptr, nullptr);
        if (answer != IDRETRY)
            return;
        m_applying = true;
        m_controller.Begin(
            elevated ? EffectController::Action::UpdateElevated : EffectController::Action::Update, m_window);
        Busy(true);
        m_view.Notice(elevated ? L"正在请求管理员授权并更新…" : L"正在重启占用进程并更新，稍等片刻…");
    }

    void Initialize(HWND window) {
        m_window = window;
        m_loading = true;
        m_view.Initialize(window, GetDpiForWindow(window));
        COLORREF caption = m_view.Colors().Background, text = m_view.Colors().Text;
        DwmSetWindowAttribute(window, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
        DwmSetWindowAttribute(window, DWMWA_TEXT_COLOR, &text, sizeof(text));
        BOOL dark = FALSE;
        DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        RECT size{0, 0, m_view.Scale(920), m_view.Scale(704)};
        AdjustWindowRectExForDpi(&size, static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE)), FALSE,
                                 static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE)),
                                 GetDpiForWindow(window));
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
        int width = std::min<int>(size.right - size.left, monitor.rcWork.right - monitor.rcWork.left);
        int height = std::min<int>(size.bottom - size.top, monitor.rcWork.bottom - monitor.rcWork.top);
        SetWindowPos(window, nullptr,
                     monitor.rcWork.left + (monitor.rcWork.right - monitor.rcWork.left - width) / 2,
                     monitor.rcWork.top + (monitor.rcWork.bottom - monitor.rcWork.top - height) / 2, width,
                     height, SWP_NOZORDER | SWP_NOACTIVATE);
        m_view.Show({});
        try {
            m_view.Show(LoadSettings(m_path));
        } catch (const std::exception& error) {
            Report(error);
        }
        m_view.MarkSaved();
        m_loading = false;
        Status();
        SetTimer(window, 1, 1000, nullptr);
        RequestWallpaper();
    }

    void RequestWallpaper(bool force = true) {
        auto monitor = MonitorFromWindow(m_window, MONITOR_DEFAULTTONEAREST);
        if (force || monitor != m_themeMonitor) {
            m_themeMonitor = monitor;
            m_wallpaper.Request(m_window);
        }
    }

    void UpdatePalette() {
        auto colors = m_wallpaper.Take();
        if (!colors || *colors == m_view.Colors())
            return;
        m_view.ApplyPalette(*colors);
        DwmSetWindowAttribute(m_window, DWMWA_CAPTION_COLOR, &colors->Background, sizeof(COLORREF));
        DwmSetWindowAttribute(m_window, DWMWA_TEXT_COLOR, &colors->Text, sizeof(COLORREF));
        EnumThreadWindows(
            GetCurrentThreadId(),
            [](HWND popup, LPARAM owner) -> BOOL {
                if (GetWindow(popup, GW_OWNER) == reinterpret_cast<HWND>(owner))
                    SendMessageW(popup, WM_THEMECHANGED, 0, 0);
                return TRUE;
            },
            reinterpret_cast<LPARAM>(m_window));
    }

    void Report(const std::exception& error) {
        int count = MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, nullptr, 0);
        std::wstring text(count ? count : 1, L'\0');
        if (count)
            MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, text.data(), count);
        text.pop_back();
        m_view.Notice(std::move(text), true);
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
            case WM_ACTIVATE:
                if (LOWORD(wParam) != WA_INACTIVE && !self->m_loading)
                    self->RefreshStartup();
                return FALSE;
            case WallpaperTheme::Changed:
                self->UpdatePalette();
                return TRUE;
            case WM_DRAWITEM:
                return controls::DrawComboItem(*reinterpret_cast<DRAWITEMSTRUCT*>(lParam));
            case WM_MEASUREITEM:
                if (auto* item = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
                    item->CtlType == ODT_COMBOBOX) {
                    item->itemHeight = self->m_view.Scale(42);
                    return TRUE;
                }
                return FALSE;
            case WM_SIZE:
                if (wParam == SIZE_MINIMIZED) {
                    if (!self->m_minimized) {
                        self->m_minimized = true;
                        auto style = GetWindowLongPtrW(window, GWL_STYLE);
                        SetWindowLongPtrW(window, GWL_STYLE, style & ~WS_CLIPCHILDREN);
                    }
                    return TRUE;
                }
                if (wParam != SIZE_RESTORED && wParam != SIZE_MAXIMIZED)
                    return FALSE;
                self->m_view.Layout();
                if (self->m_minimized) {
                    self->m_minimized = false;
                    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
                    auto style = GetWindowLongPtrW(window, GWL_STYLE);
                    SetWindowLongPtrW(window, GWL_STYLE, style | WS_CLIPCHILDREN);
                }
                return TRUE;
            case WM_SETTINGCHANGE:
                if (wParam != SPI_SETDESKWALLPAPER && wParam != 0)
                    return FALSE;
                [[fallthrough]];
            case WM_DISPLAYCHANGE:
                self->m_view.RefreshLimits();
                preview::RefreshGlassPreview(self->m_view.Find(IDC_PREVIEW));
                [[fallthrough]];
            case WM_THEMECHANGED:
                SetTimer(window, 2, 150, nullptr);
                return TRUE;
            case WM_MOVE:
                self->m_view.RefreshLimits();
                self->RequestWallpaper(false);
                return TRUE;
            case WM_MOUSEWHEEL:
                self->m_view.Wheel(static_cast<short>(HIWORD(wParam)));
                return TRUE;
            case WM_VSCROLL:
                self->m_view.Scroll(LOWORD(wParam));
                return TRUE;
            case controls::Shortcut:
                if (LOWORD(wParam) == 'S' && HIWORD(wParam) == MOD_CONTROL)
                    self->Command(IDC_SAVE, BN_CLICKED);
                return TRUE;
            case controls::FocusChanged:
                self->m_view.EnsureVisible(static_cast<int>(wParam));
                return TRUE;
            case WM_DPICHANGED: {
                self->m_view.SetDpi(HIWORD(wParam));
                auto& size = *reinterpret_cast<RECT*>(lParam);
                SetWindowPos(window, nullptr, size.left, size.top, size.right - size.left,
                             size.bottom - size.top, SWP_NOZORDER | SWP_NOACTIVATE);
                return TRUE;
            }
            case WM_GETMINMAXINFO: {
                auto* limits = reinterpret_cast<MINMAXINFO*>(lParam);
                RECT size{0, 0, self->m_view.Scale(840), self->m_view.Scale(460)};
                AdjustWindowRectExForDpi(&size, static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE)),
                                         FALSE, static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE)),
                                         GetDpiForWindow(window));
                limits->ptMinTrackSize = {size.right - size.left, size.bottom - size.top};
                return TRUE;
            }
            case WM_ERASEBKGND: {
                auto dc = reinterpret_cast<HDC>(wParam);
                RECT area{};
                GetClientRect(window, &area);
                SetDCBrushColor(dc, self->m_view.Colors().Background);
                if (!FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH))))
                    return FALSE;
                SetWindowLongPtrW(window, DWLP_MSGRESULT, TRUE);
                return TRUE;
            }
            case WM_PAINT: {
                PAINTSTRUCT paint{};
                HDC dc = BeginPaint(window, &paint);
                RECT area{};
                GetClientRect(window, &area);
                HDC buffer = CreateCompatibleDC(dc);
                HBITMAP bitmap =
                    CreateCompatibleBitmap(dc, std::max<LONG>(1, area.right), std::max<LONG>(1, area.bottom));
                auto previous = SelectObject(buffer, bitmap);
                self->m_view.Paint(buffer);
                BitBlt(dc, 0, 0, area.right, area.bottom, buffer, 0, 0, SRCCOPY);
                SelectObject(buffer, previous);
                DeleteObject(bitmap);
                DeleteDC(buffer);
                EndPaint(window, &paint);
                return TRUE;
            }
            case WM_PRINTCLIENT:
                self->m_view.Paint(reinterpret_cast<HDC>(wParam));
                return TRUE;
            case WM_CTLCOLORSTATIC:
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORLISTBOX:
                return reinterpret_cast<INT_PTR>(
                    self->m_view.ControlColor(reinterpret_cast<HDC>(wParam), reinterpret_cast<HWND>(lParam)));
            case WM_HSCROLL:
                if (!self->m_controller.Busy())
                    self->m_view.SliderValue(reinterpret_cast<HWND>(lParam));
                return TRUE;
            case WM_NOTIFY:
                if (controls::PaintNotification(reinterpret_cast<NMHDR*>(lParam))) {
                    SetWindowLongPtrW(window, DWLP_MSGRESULT, CDRF_SKIPDEFAULT);
                    return TRUE;
                }
                return FALSE;
            case DM_GETDEFID:
                SetWindowLongPtrW(window, DWLP_MSGRESULT, MAKELRESULT(IDC_APPLY, DC_HASDEFID));
                return TRUE;
            case WM_COMMAND:
                if (LOWORD(wParam) == IDCANCEL)
                    self->Close();
                else
                    self->Command(LOWORD(wParam), HIWORD(wParam));
                return TRUE;
            case WM_TIMER:
                if (wParam == 2) {
                    KillTimer(window, 2);
                    self->RequestWallpaper();
                    return TRUE;
                }
                if (self->m_report.valid() &&
                    self->m_report.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                    auto report = self->m_report.get();
                    self->m_view.Notice(L"诊断包已保存，可在操作详情中查看路径\n" + report.wstring());
                    self->Status();
                }
                if (auto result = self->m_controller.Poll()) {
                    if (result->success && self->m_applying)
                        self->m_pending = false;
                    self->Busy(false);
                    self->Status();
                    self->m_view.Notice(result->message, !result->success);
                    self->Recover(*result);
                } else if (!self->m_controller.Busy())
                    self->Status();
                return TRUE;
            case WM_CLOSE:
                self->Close();
                return TRUE;
            }
        } catch (const SettingError& error) {
            int id = ControlId(error.field);
            self->m_view.Reveal(id);
            SetFocus(self->m_view.Find(id));
            SendMessageW(self->m_view.Find(id), EM_SETSEL, 0, -1);
            self->Report(error);
        } catch (const std::exception& error) {
            self->Report(error);
            if (message == WM_INITDIALOG)
                EndDialog(window, 1);
        } catch (...) {
            MessageBoxW(window, L"设置窗口遇到错误，请重试", Title, MB_OK | MB_ICONERROR);
        }
        return FALSE;
    }

    HWND m_window = nullptr;
    const std::filesystem::path m_executable = ExecutablePath();
    std::filesystem::path m_path = m_executable.parent_path() / L"GlassDockbar.ini";
    EffectController m_controller{m_executable};
    startup::Registration m_registration = startup::Registration::Missing;
    std::future<std::filesystem::path> m_report;
    bool m_detailed = false;
    SettingsView m_view;
    WallpaperTheme m_wallpaper;
    HMONITOR m_themeMonitor = nullptr;
    bool m_loading = false, m_pending = false, m_applying = false, m_minimized = false;
};

} // namespace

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
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&controls);
    return SettingsWindow{}.Run();
}

} // namespace glass::gui
