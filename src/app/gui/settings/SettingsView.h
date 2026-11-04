#pragma once
#include "AppIcon.h"
#include "app/EffectProcess.h"
#include "SettingsForm.h"
#include "theme/SettingsTheme.h"
#include "SettingsPages.h"
#include "TitleBar.h"
#include "controls/PageTransition.h"
#include <string>
#include <vector>

namespace glass::gui {

class SettingsView {
public:
    void Initialize(HWND window, UINT dpi);
    void SetDpi(UINT dpi);
    void ApplyPalette(const ThemePalette& palette);
    const ThemePalette& Colors() const {
        return m_theme.Colors();
    }
    void RefreshLimits();
    void Normalize(int control);
    void Layout();
    void Paint(HDC dc) const;
    HBRUSH ControlColor(HDC dc, HWND control) const;
    void SelectPage(int page);
    void Reveal(int control);
    void EnsureVisible(int control);
    void Scroll(UINT command);
    void Wheel(short delta);
    void Changed(int control = 0);
    void Show(const AppSettings& settings);
    const AppSettings& Value() const {
        return m_form.Draft().Value();
    }
    const AppSettings& Read() const {
        return m_form.Draft().Read();
    }
    bool Dirty() const {
        return m_form.Draft().Dirty();
    }
    bool Loading() const {
        return m_form.Loading();
    }
    void MarkSaved() {
        m_form.Draft().MarkSaved();
    }
    std::uint32_t Color(int id) const {
        return m_form.Color(id);
    }
    void SetColor(int id, std::uint32_t color);
    HWND Find(int id) const;
    int SliderValue(HWND slider);
    void Status(EffectState state, bool dirty, bool pending, bool busy);
    void Notice(std::wstring message, bool error = false);
    const std::wstring& Details() const;
    int Scale(int value) const;

private:
    struct Control {
        HWND window;
        int page;
        Font font;
    };
    HWND Add(const wchar_t* type, const wchar_t* text, int id, DWORD style, int page,
             Font font = Font::BodyLarge);
    void Place(int id, int x, int y, int width, int height);
    void LayoutContent();
    void ScrollTo(int offset, bool animate = false);
    RECT Rect(int x, int y, int width, int height) const;
    void UpdatePreview();
    void FocusPreview(int control);
    HWND m_window = nullptr;
    HWND m_viewport = nullptr;
    HWND m_content = nullptr;
    HWND m_appearancePanel = nullptr;
    SettingsTheme m_theme;
    controls::PageTransition m_transition;
    AppIcon m_icon;
    TitleBar m_titleBar;
    SettingsPages m_pages{m_theme, m_icon, [this](int id) { return Find(id); }};
    SettingsForm m_form;
    std::vector<Control> m_controls;
    int m_page = 0, m_width = 920, m_height = 704;
    bool m_pageInitialized = false;
    int m_invalid = 0;
    int m_scroll = 0;
    double m_wheelRemainder = 0;
    int m_dockWidthLimit = 0;
    int m_viewTop = 100, m_previewHeight = 200, m_previewTarget = 0;
    EffectState m_effectState = EffectState::Stopped;
    bool m_error = false;
    bool m_statusInitialized = false, m_dirty = false, m_pending = false, m_busy = false;
    std::wstring m_details;
};

} // namespace glass::gui
