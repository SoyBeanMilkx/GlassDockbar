#include "preview/GlassPreview.h"
#include "SettingsView.h"
#include "DockLimits.h"
#include "SettingsFields.h"
#include "controls/Controls.h"
#include "preview/PreviewCatalog.h"
#include <GlassSettings.h>
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <stdexcept>

namespace glass::gui {
namespace {

constexpr int PageHeaderHeight = 100;
constexpr const wchar_t* Titles[]{L"效果与预览", L"布局与行为", L"关于"};
constexpr const wchar_t* Subtitles[]{L"选择哪些地方使用玻璃，让桌面保持统一", L"调整轮廓、间距与窗口行为",
                                     L"一块轻盈的玻璃，一张更清爽的桌面"};

struct RedrawBatch {
    HWND window;
    explicit RedrawBatch(HWND handle) : window(handle) {
        SendMessageW(window, WM_SETREDRAW, FALSE, 0);
    }
    ~RedrawBatch() {
        SendMessageW(window, WM_SETREDRAW, TRUE, 0);
    }
};

std::wstring Text(HWND window) {
    wchar_t value[256]{};
    GetWindowTextW(window, value, std::size(value));
    return value;
}

void SetText(HWND window, const wchar_t* text) {
    if (Text(window) != text)
        SetWindowTextW(window, text);
}

void Position(HWND window, int x, int y, int width, int height) {
    RECT before{};
    GetWindowRect(window, &before);
    MapWindowPoints(nullptr, GetParent(window), reinterpret_cast<POINT*>(&before), 2);
    if (before.left == x && before.top == y && before.right == x + width && before.bottom == y + height)
        return;
    SetWindowPos(window, nullptr, x, y, width, height,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS);
}

} // namespace

HWND SettingsView::Find(int id) const {
    auto found = std::find_if(m_controls.begin(), m_controls.end(),
                              [id](const auto& item) { return GetDlgCtrlID(item.window) == id; });
    return found == m_controls.end() ? nullptr : found->window;
}

HWND SettingsView::Add(const wchar_t* type, const wchar_t* text, int id, DWORD style, int page, Font font) {
    HWND control = CreateWindowExW(0, type, text, WS_CHILD | WS_CLIPSIBLINGS | style, 0, 0, 0, 0,
                                   page < 0    ? m_window
                                   : page == 3 ? m_appearancePanel
                                               : m_content,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   GetModuleHandleW(nullptr), nullptr);
    if (!control)
        throw std::runtime_error("Cannot create settings control");
    if (!wcscmp(type, L"BUTTON") && id != IDC_AUTHOR)
        font = Font::LabelLarge;
    m_theme.Attach(control, font);
    if (!wcscmp(type, L"BUTTON")) {
        if ((style & BS_TYPEMASK) == BS_AUTOCHECKBOX)
            controls::AttachSwitchButton(control, m_theme);
        else if (id >= IDC_NAV_EFFECTS && id <= IDC_NAV_ABOUT)
            controls::AttachNavigationItem(control, m_theme,
                                           static_cast<controls::NavigationIcon>(id - IDC_NAV_EFFECTS));
        else if (id == IDC_AUTHOR)
            controls::AttachLinkButton(control, m_theme);
        else
            controls::AttachActionButton(control, m_theme,
                                         id == IDC_APPLY ? controls::ButtonStyle::Filled
                                                         : controls::ButtonStyle::Outlined);
    } else if (!wcscmp(type, TRACKBAR_CLASSW))
        controls::AttachSlider(control, m_theme);
    else if (!wcscmp(type, L"SCROLLBAR"))
        controls::AttachScrollBar(control, m_theme);
    else if (!wcscmp(type, L"COMBOBOX"))
        controls::AttachComboBox(control, m_theme);
    else if (id == IDC_PREVIEW)
        preview::AttachGlassPreview(control, m_theme);
    else if (!wcscmp(type, L"STATIC"))
        controls::AttachLabel(control, m_theme);
    else if (!wcscmp(type, L"EDIT"))
        controls::AttachInput(control, m_theme);
    m_controls.push_back({control, page, font});
    m_form.Bind(id, control);
    return control;
}

void SettingsView::Initialize(HWND window, UINT dpi) {
    m_window = window;
    // The view owns both font scaling and layout; suppress the dialog manager's second scaling pass.
    SetDialogDpiChangeBehavior(window, DDC_DISABLE_ALL, DDC_DISABLE_ALL);
    m_theme.SetDpi(dpi);
    m_theme.Bind(window);
    m_icon.Attach(window, dpi);
    m_transition.Initialize(
        window, m_theme, this, [](void* context, HDC dc) { static_cast<SettingsView*>(context)->Paint(dc); },
        IDC_PAGE_TRANSITION);
    for (int page = 0; page < 3; ++page)
        Add(L"BUTTON", Titles[page], IDC_NAV_EFFECTS + page,
            BS_RADIOBUTTON | WS_TABSTOP | (page == 0 ? WS_GROUP : 0), -1);
    m_viewport = controls::CreateScrollPanel(window, IDC_CONTENT_PANEL, m_theme, nullptr, nullptr);
    m_content =
        controls::CreateScrollPanel(m_viewport, IDC_CONTENT_BODY, m_theme, this, [](void* context, HDC dc) {
            auto& view = *static_cast<SettingsView*>(context);
            view.m_pages.Paint(dc, view.m_invalid, view.m_form.Draft().Component());
        });
    m_appearancePanel = controls::CreateScrollPanel(m_content, IDC_APPEARANCE_PANEL, m_theme, this,
                                                    [](void* context, HDC dc) {
                                                        auto& view = *static_cast<SettingsView*>(context);
                                                        view.m_pages.PaintAppearance(dc, view.m_invalid);
                                                    });
    Add(L"STATIC", L"桌面效果预览", IDC_PREVIEW, 0, -2);
    auto previewTarget =
        Add(L"COMBOBOX", L"预览内容", IDC_PREVIEW_TARGET,
            CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL | WS_TABSTOP, -2);
    for (const auto& target : preview::Targets)
        SendMessageW(previewTarget, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(target.name));
    SendMessageW(previewTarget, CB_SETCURSEL, 0, 0);
    Add(L"STATIC", L"", IDC_STATUS, SS_CENTER | SS_CENTERIMAGE, -1, Font::LabelMedium);
    Add(L"STATIC", L"", IDC_FEEDBACK, SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS, -1, Font::BodyMedium);
    Add(L"BUTTON", L"查看详情", IDC_DETAILS, BS_PUSHBUTTON | WS_TABSTOP, -1);
    Add(L"SCROLLBAR", L"滚动设置", IDC_CONTENT_SCROLL, SBS_VERT, -1);
    m_pages.Create(m_content, m_appearancePanel,
                   [this](auto type, auto text, int id, DWORD style, int page, Font font) {
                       return Add(type, text, id, style, page, font);
                   });
    Add(L"BUTTON", L"恢复默认", IDC_DEFAULTS, BS_PUSHBUTTON | WS_TABSTOP, -1);
    Add(L"BUTTON", L"停用效果", IDC_DISABLE, BS_PUSHBUTTON | WS_TABSTOP, -1);
    Add(L"BUTTON", L"仅保存", IDC_SAVE, BS_PUSHBUTTON | WS_TABSTOP, -1);
    Add(L"BUTTON", L"启用效果", IDC_APPLY, BS_PUSHBUTTON | WS_TABSTOP, -1);
    Add(L"BUTTON", L"Yuuki", IDC_AUTHOR, BS_PUSHBUTTON | WS_TABSTOP, -1, Font::BodyMedium);
    Show({});
    RefreshLimits();
    Notice(L"调整参数后，点击“启用效果”即可应用");
    SelectPage(0);
    m_titleBar.Attach(window);
    Layout();
}

int SettingsView::Scale(int value) const {
    return m_theme.Scale(value);
}

RECT SettingsView::Rect(int x, int y, int width, int height) const {
    return {Scale(x), Scale(y), Scale(x + width), Scale(y + height)};
}

void SettingsView::Place(int id, int x, int y, int width, int height) {
    HWND window = Find(id);
    if (GetParent(window) != m_window) {
        x -= SidebarWidth + Margin;
        y -= GetParent(window) == m_appearancePanel ? AppearanceTop : 100;
    } else
        y += TitleBar::Height;
    Position(window, Scale(x), Scale(y), Scale(width), Scale(height));
}

void SettingsView::Layout() {
    if (!m_window)
        return;
    m_transition.Cancel();
    RECT client{};
    GetClientRect(m_window, &client);
    m_width = MulDiv(client.right, 96, static_cast<int>(Scale(96)));
    m_height = (client.bottom - Scale(TitleBar::Height)) * 96 / Scale(96);
    RefreshLimits();
    m_previewHeight = std::clamp((m_height - 204) * 2 / 5, 96, 232);
    for (int page = 0; page < 3; ++page)
        Place(IDC_NAV_EFFECTS + page, 12, 116 + page * 50, SidebarWidth - 24, 44);
    Place(IDC_AUTHOR, 80, m_height - 40, 40, 24);
    Place(IDC_STATUS, m_width - 158, 30, 126, 30);
    HRGN badge = CreateRoundRectRgn(0, 0, Scale(126), Scale(30), Scale(30), Scale(30));
    if (!SetWindowRgn(Find(IDC_STATUS), badge, FALSE))
        DeleteObject(badge);
    int footer = m_height - 92;
    Place(IDC_FEEDBACK, SidebarWidth + Margin, footer + 10, m_width - SidebarWidth - 158, 24);
    Place(IDC_DETAILS, m_width - 116, footer + 8, 84, 28);
    Place(IDC_DEFAULTS, SidebarWidth + Margin, footer + 44, 92, 36);
    Place(IDC_DISABLE, m_width - 360, footer + 44, 94, 36);
    Place(IDC_SAVE, m_width - 256, footer + 44, 88, 36);
    Place(IDC_APPLY, m_width - 158, footer + 44, 126, 36);
    LayoutContent();
    RedrawWindow(m_window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void SettingsView::LayoutContent() {
    m_viewTop = m_page == 2 ? PageHeaderHeight : 104 + m_previewHeight + 24;
    int viewport = std::max(1, m_height - 104 - m_viewTop);
    Position(m_viewport, Scale(SidebarWidth + Margin), Scale(m_viewTop + TitleBar::Height),
             Scale(m_width - SidebarWidth - 2 * Margin), Scale(viewport));
    int contentHeight = SettingsPages::Height(m_page);
    m_scroll = std::clamp(m_scroll, 0, std::max(0, contentHeight - viewport));
    Position(m_content, 0, -Scale(m_scroll), Scale(m_width - SidebarWidth - 2 * Margin),
             Scale(std::max(contentHeight, viewport)));
    controls::ScrollPanelTo(m_viewport, m_content, Scale(m_scroll), false);
    Position(m_appearancePanel, 0, Scale(AppearanceTop - 100), Scale(m_width - SidebarWidth - 2 * Margin),
             Scale(AppearanceHeight));
    ShowWindow(m_appearancePanel, m_page == 0 ? SW_SHOWNA : SW_HIDE);
    SCROLLINFO scroll{sizeof(scroll),
                      SIF_RANGE | SIF_PAGE | SIF_POS,
                      0,
                      contentHeight - 1,
                      static_cast<UINT>(viewport),
                      m_scroll,
                      0};
    SetScrollInfo(Find(IDC_CONTENT_SCROLL), SB_CTL, &scroll, TRUE);
    Place(IDC_CONTENT_SCROLL, m_width - 22, m_viewTop, 14, viewport);
    ShowWindow(Find(IDC_CONTENT_SCROLL), contentHeight > viewport ? SW_SHOWNA : SW_HIDE);
    int left = SidebarWidth + Margin, width = m_width - left - Margin;
    Place(IDC_PREVIEW, left, 104, width, m_previewHeight);
    Place(IDC_PREVIEW_TARGET, m_width - Margin - 228, 64, 228, 180);
    SendMessageW(Find(IDC_PREVIEW_TARGET), CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), Scale(30));
    SendMessageW(Find(IDC_PREVIEW_TARGET), CB_SETITEMHEIGHT, 0, Scale(42));
    m_pages.Layout(m_page, m_width);
    controls::InvalidateScrollPanel(m_content);
    controls::InvalidateScrollPanel(m_appearancePanel);
    RedrawWindow(m_content, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void SettingsView::SetDpi(UINT dpi) {
    m_theme.SetDpi(dpi);
    m_icon.Attach(m_window, dpi);
    for (const auto& control : m_controls) {
        SendMessageW(control.window, WM_SETFONT, reinterpret_cast<WPARAM>(m_theme.Typeface(control.font)),
                     FALSE);
    }
    Layout();
}

void SettingsView::ApplyPalette(const ThemePalette& palette) {
    if (!m_theme.Apply(palette))
        return;
    m_transition.Cancel();
    m_theme.Refresh(m_window);
}

void SettingsView::RefreshLimits() {
    if (!m_window || !Find(IDC_DOCK_WIDTH))
        return;
    int maximum = DockWidthLimit(m_window);
    if (maximum == m_dockWidthLimit)
        return;
    m_dockWidthLimit = maximum;
    SendMessageW(Find(IDC_DOCK_WIDTH + SliderOffset), TBM_SETRANGEMAX, TRUE, maximum);
    auto hint = L"0 为自动；上限 " + std::to_wstring(maximum) + L" DIP";
    SetWindowTextW(Find(IDC_DOCK_WIDTH + HintOffset), hint.c_str());
    m_form.WidthLimit(maximum);
    Layout();
    UpdatePreview();
}

void SettingsView::Normalize(int id) {
    m_form.Normalize(id);
    Changed(id);
}

void SettingsView::SelectPage(int page) {
    if (page < 0 || page >= 3)
        return;
    if (m_pageInitialized && page == m_page)
        return;
    if (m_pageInitialized)
        m_transition.Begin(Rect(SidebarWidth, TitleBar::Height + PageHeaderHeight, m_width - SidebarWidth,
                                m_height - PageHeaderHeight - 92));
    m_page = page;
    m_previewTarget = 0;
    SendMessageW(Find(IDC_PREVIEW_TARGET), CB_SETCURSEL, 0, 0);
    m_scroll = 0;
    m_wheelRemainder = 0;
    {
        // Batch native visibility/geometry changes. Otherwise ShowWindow may paint the
        // new preview at its old size before the destination layout has been installed.
        RedrawBatch redraw(m_viewport);
        for (const auto& control : m_controls) {
            bool visible = control.page == -1 || control.page == m_page ||
                           (control.page == -2 && m_page != 2) || control.page == 3;
            if (GetDlgCtrlID(control.window) == IDC_DETAILS)
                visible = m_error;
            if (visible != bool(GetWindowLongPtrW(control.window, GWL_STYLE) & WS_VISIBLE))
                ShowWindow(control.window, visible ? SW_SHOWNA : SW_HIDE);
        }
        UpdatePreview();
        if (m_pageInitialized)
            LayoutContent();
        else
            Layout();
    }
    m_pageInitialized = true;
    m_transition.Commit();
    // Start selection feedback after preparing the page, so a cold preview cannot skip its first frames.
    for (int index = 0; index < 3; ++index)
        controls::SelectNavigationItem(Find(IDC_NAV_EFFECTS + index), index == m_page);
    InvalidateRect(m_window, nullptr, FALSE);
}

void SettingsView::EnsureVisible(int control) {
    HWND window = Find(control);
    if (std::none_of(m_controls.begin(), m_controls.end(),
                     [window](const auto& item) { return item.window == window && item.page >= 0; }))
        return;
    m_transition.Cancel();
    FocusPreview(control);
    UpdatePreview();
    RECT content{};
    GetWindowRect(m_content, &content);
    MapWindowPoints(nullptr, m_viewport, reinterpret_cast<POINT*>(&content), 2);
    int scroll = -MulDiv(content.top, 96, Scale(96));
    RECT bounds{};
    GetWindowRect(window, &bounds);
    MapWindowPoints(nullptr, m_window, reinterpret_cast<POINT*>(&bounds), 2);
    OffsetRect(&bounds, 0, -Scale(TitleBar::Height));
    int top = MulDiv(bounds.top, 96, Scale(96)), bottom = MulDiv(bounds.bottom, 96, Scale(96));
    if (top < m_viewTop + 8)
        scroll -= m_viewTop + 8 - top;
    else if (bottom > m_height - 112)
        scroll += bottom - (m_height - 112);
    // Stop an in-flight wheel transition before the user edits a moving field.
    ScrollTo(scroll);
}

void SettingsView::ScrollTo(int offset, bool animate) {
    m_transition.Cancel();
    HWND scrollbar = Find(IDC_CONTENT_SCROLL);
    SCROLLINFO info{};
    info.cbSize = sizeof(info);
    info.fMask = SIF_RANGE | SIF_PAGE;
    GetScrollInfo(scrollbar, SB_CTL, &info);
    m_scroll = std::clamp(offset, 0, std::max(0, info.nMax - static_cast<int>(info.nPage) + 1));
    SetScrollPos(scrollbar, SB_CTL, m_scroll, TRUE);
    controls::ScrollPanelTo(m_viewport, m_content, Scale(m_scroll), animate);
}

void SettingsView::Scroll(UINT command) {
    SCROLLINFO info{};
    info.cbSize = sizeof(info);
    info.fMask = SIF_ALL;
    GetScrollInfo(Find(IDC_CONTENT_SCROLL), SB_CTL, &info);
    if (command == SB_THUMBTRACK || command == SB_THUMBPOSITION)
        m_scroll = info.nTrackPos;
    else if (command == SB_LINEUP || command == SB_LINEDOWN)
        m_scroll += command == SB_LINEUP ? -32 : 32;
    else if (command == SB_PAGEUP || command == SB_PAGEDOWN)
        m_scroll += command == SB_PAGEUP ? -static_cast<int>(info.nPage) : static_cast<int>(info.nPage);
    else if (command == SB_TOP || command == SB_BOTTOM)
        m_scroll = command == SB_TOP ? 0 : info.nMax;
    else
        return;
    ScrollTo(m_scroll);
}

void SettingsView::Wheel(short delta) {
    m_wheelRemainder += double(delta) * 48 / WHEEL_DELTA;
    int distance = static_cast<int>(m_wheelRemainder);
    m_wheelRemainder -= distance;
    if (distance)
        ScrollTo(m_scroll - distance, true);
}

void SettingsView::Reveal(int control) {
    for (const auto& item : m_controls) {
        if (GetDlgCtrlID(item.window) == control && item.page >= 0) {
            SelectPage(item.page == 3 ? 0 : item.page);
            EnsureVisible(control);
            m_invalid = control;
            return;
        }
    }
}

void SettingsView::Changed(int control) {
    if (m_form.Loading())
        return;
    m_form.Changed(control);
    m_transition.Cancel();
    if (control == IDC_PREVIEW_TARGET) {
        int target = static_cast<int>(SendMessageW(Find(control), CB_GETCURSEL, 0, 0));
        if (target < 0 || target >= static_cast<int>(preview::Targets.size()))
            return;
        if (m_page == 0 && preview::Targets[target].mode == preview::PreviewMode::Component) {
            try {
                m_form.Select(preview::Targets[target].component);
            } catch (...) {
                SendMessageW(Find(control), CB_SETCURSEL, m_previewTarget, 0);
                throw;
            }
        }
        m_previewTarget = target;
        control = 0;
    }
    bool validationChanged = m_invalid && (!control || control == m_invalid);
    if (!control || control == m_invalid)
        m_invalid = 0;
    for (const auto& field : Numbers) {
        if (!control || control == field.id) {
            int value = static_cast<int>(std::lround(m_form.Draft().Number(Binding(field.id)->field)));
            HWND slider = Find(field.id + SliderOffset);
            if (SendMessageW(slider, TBM_GETPOS, 0, 0) != value)
                SendMessageW(slider, TBM_SETPOS, TRUE, value);
        }
    }
    if (!control || validationChanged) {
        controls::InvalidateScrollPanel(m_content);
        controls::InvalidateScrollPanel(m_appearancePanel);
    }
    if (!control || control == IDC_MASK_COLOR || control == IDC_AUTO_COLOR)
        controls::InvalidateControl(Find(IDC_MASK_PICK));
    if (!control || control == IDC_TINT_COLOR)
        controls::InvalidateControl(Find(IDC_TINT_PICK));
    FocusPreview(control);
    UpdatePreview();
}

void SettingsView::FocusPreview(int control) {
    if (control >= SliderOffset && control < SliderOffset + 2000)
        control -= SliderOffset;
    int target = -1;
    if (m_page == 0) {
        if (std::find(std::begin(Targets), std::end(Targets), control) != std::end(Targets))
            target = preview::TargetIndex(preview::PreviewMode::Overview);
        else if (control == IDC_TINT_COLOR || control == IDC_TINT_OPACITY || control == IDC_TINT_PICK)
            target = preview::TargetIndex(preview::PreviewMode::Fallback);
        else if (std::find(std::begin(MaterialFields), std::end(MaterialFields), control) !=
                     std::end(MaterialFields) ||
                 control == IDC_MASK_PICK)
            target = preview::TargetIndex(preview::PreviewMode::Component, m_form.Draft().Component());
    } else if (m_page == 1) {
        if (control == IDC_MAXIMIZE || control == IDC_WINDOW_GAP)
            target = preview::TargetIndex(preview::PreviewMode::Window);
        else if (std::find(std::begin(DockFields), std::end(DockFields), control) != std::end(DockFields) ||
                 control == IDC_ADAPTIVE_CONTENT)
            target = preview::TargetIndex(preview::PreviewMode::Component, GlassComponent::Dock);
        else {
            auto found = std::find(std::begin(CornerFields), std::end(CornerFields), control);
            if (found != std::end(CornerFields))
                target = preview::TargetIndex(preview::PreviewMode::Component, CornerComponent(control));
        }
    }
    if (target >= 0 && target != m_previewTarget) {
        m_previewTarget = target;
        SendMessageW(Find(IDC_PREVIEW_TARGET), CB_SETCURSEL, target, 0);
    }
}

void SettingsView::Show(const AppSettings& settings) {
    m_form.Show(settings);
    m_form.WidthLimit(DockWidthLimit(m_window));
    Changed();
}

void SettingsView::SetColor(int id, std::uint32_t color) {
    m_form.SetColor(id, color);
    Changed(id);
}

int SettingsView::SliderValue(HWND slider) {
    int id = GetDlgCtrlID(slider) - SliderOffset;
    for (const auto& field : Numbers) {
        if (field.id == id) {
            auto value = std::to_wstring(SendMessageW(slider, TBM_GETPOS, 0, 0));
            SetText(Find(id), value.c_str());
            return id;
        }
    }
    return 0;
}

void SettingsView::Status(EffectState state, bool dirty, bool pending, bool busy) {
    if (m_statusInitialized && m_effectState == state && m_dirty == dirty && m_pending == pending &&
        m_busy == busy)
        return;
    m_statusInitialized = true;
    m_effectState = state;
    bool running = state == EffectState::Ready;
    m_dirty = dirty;
    m_pending = pending;
    m_busy = busy;
    SetText(Find(IDC_STATUS), busy                            ? L"正在处理…"
                              : running                       ? L"● 效果已启用"
                              : state == EffectState::Pending ? L"○ 尚未就绪"
                                                              : L"○ 效果已停用");
    SetText(Find(IDC_APPLY), busy ? L"正在处理…" : running ? L"应用更改" : L"启用效果");
    for (const auto& item : m_controls) {
        int id = GetDlgCtrlID(item.window);
        bool editable = Binding(id) || Binding(id - SliderOffset) || id == IDC_PREVIEW_TARGET ||
                        id == IDC_MASK_PICK || id == IDC_TINT_PICK || id == IDC_DEFAULTS || id == IDC_APPLY;
        if (editable && static_cast<bool>(IsWindowEnabled(item.window)) == busy)
            EnableWindow(item.window, !busy);
    }
    m_form.Enable(busy);
    EnableWindow(Find(IDC_SAVE), !busy && dirty);
    EnableWindow(Find(IDC_DISABLE), !busy && state != EffectState::Stopped);
    if (dirty)
        Notice(L"有尚未保存的修改", false);
    else if (pending && !m_error && !busy)
        Notice(L"配置已保存，应用后即可生效", false);
    controls::InvalidateControl(Find(IDC_STATUS));
    InvalidateRect(m_window, nullptr, FALSE);
}

void SettingsView::Notice(std::wstring message, bool error) {
    if (m_details == message && m_error == error)
        return;
    m_details = std::move(message);
    m_error = error;
    auto firstLine = m_details.substr(0, m_details.find(L'\n'));
    SetText(Find(IDC_FEEDBACK), firstLine.c_str());
    ShowWindow(Find(IDC_DETAILS), error ? SW_SHOWNA : SW_HIDE);
    controls::InvalidateControl(Find(IDC_FEEDBACK));
}

const std::wstring& SettingsView::Details() const {
    return m_details;
}

HBRUSH SettingsView::ControlColor(HDC dc, HWND control) const {
    int id = GetDlgCtrlID(control);
    if (id == IDC_AUTHOR || id == IDC_PREVIEW_TARGET) {
        SetDCBrushColor(dc, id == IDC_AUTHOR ? m_theme.Colors().Sidebar : m_theme.Colors().Background);
        return static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    }
    bool field = id == IDC_MASK_COLOR || id == IDC_TINT_COLOR;
    for (const auto& number : Numbers)
        field = field || id == number.id;
    COLORREF color =
        id >= HintOffset + IDC_CORNER || id == IDC_FEEDBACK ? m_theme.Colors().Muted : m_theme.Colors().Text;
    if (id == IDC_FEEDBACK && m_error)
        color = m_theme.Colors().Danger;
    if (id == IDC_STATUS)
        color = m_effectState == EffectState::Ready ? m_theme.Colors().Success : m_theme.Colors().Muted;
    if (!IsWindowEnabled(control))
        color = m_theme.Colors().Disabled;
    SetTextColor(dc, color);
    SetBkColor(dc, field ? m_theme.Colors().Field : m_theme.Colors().Card);
    return m_theme.Brush(field);
}

void SettingsView::UpdatePreview() {
    const auto& value = m_form.Draft().Value();
    preview::PreviewSettings settings;
    settings.adaptiveContent = value.dock.adaptiveContent;
    settings.dock = value.dockEnabled;
    settings.shell = value.shellGlass;
    settings.explorer = value.explorerGlass;
    settings.menus = value.contextMenuGlass;
    settings.layout = m_page == 1;
    settings.corner = value.dock.cornerRadius;
    settings.corners = value.corners;
    settings.bottom = value.dock.bottomDistance;
    settings.width = value.dock.width;
    settings.height = value.dock.height;
    settings.materials = value.glass;
    settings.maximize = value.desktop.mode;
    settings.windowGap = value.desktop.gap;
    settings.tintOpacity = value.dock.tintOpacity;
    settings.tintColor = value.dock.tintColor;
    settings.mode = preview::Targets[m_previewTarget].mode;
    settings.component = preview::Targets[m_previewTarget].component;
    preview::UpdateGlassPreview(Find(IDC_PREVIEW), settings);
}
void SettingsView::Paint(HDC dc) const {
    m_titleBar.Paint(dc, m_theme, m_icon, SidebarWidth);
    int saved = SaveDC(dc);
    OffsetViewportOrgEx(dc, 0, Scale(TitleBar::Height), nullptr);
    auto fill = [&](RECT area, COLORREF color) {
        SetDCBrushColor(dc, color);
        FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    };
    RECT body{};
    GetClientRect(m_window, &body);
    body.bottom -= Scale(TitleBar::Height);
    fill(body, m_theme.Colors().Background);
    fill({0, 0, Scale(SidebarWidth), body.bottom}, m_theme.Colors().Sidebar);
    m_icon.Draw(dc, Rect(20, 28, 34, 34));
    m_theme.Text(dc, Rect(64, 27, 108, 34), L"GlassDock", m_theme.Colors().Text, Font::TitleMedium);
    m_theme.Text(dc, Rect(20, 74, 144, 20), L"让桌面更优雅", m_theme.Colors().Muted, Font::BodyMedium);
    m_theme.Text(dc, Rect(20, m_height - 40, 54, 24), L"© 2026", m_theme.Colors().Muted, Font::BodyMedium,
                 DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    int left = SidebarWidth + Margin, width = m_width - left - Margin;
    m_theme.Text(dc, Rect(left, 25, width - 140, 40), Titles[m_page], m_theme.Colors().Text,
                 Font::HeadlineSmall);
    m_theme.Text(dc, Rect(left, 70, width - (m_page == 2 ? 0 : 244), 22), Subtitles[m_page],
                 m_theme.Colors().Muted, Font::BodyMedium,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    int footer = m_height - 92;
    fill({Scale(SidebarWidth), Scale(footer), body.right, body.bottom}, m_theme.Colors().Card);
    RestoreDC(dc, saved);
}

} // namespace glass::gui
