#include "LicenseDialog.h"
#include "ModalDialog.h"
#include "Resources.h"
#include "app/BundleResources.h"
#include "controls/Controls.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>
#include <windowsx.h>

namespace glass::gui {
namespace {
std::wstring LicenseText(int id) {
    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    HGLOBAL loaded = resource ? LoadResource(nullptr, resource) : nullptr;
    const auto* bytes = static_cast<const char*>(loaded ? LockResource(loaded) : nullptr);
    int size = resource ? static_cast<int>(SizeofResource(nullptr, resource)) : 0;
    if (!bytes || !size)
        throw std::runtime_error("Bundled license not found");
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, size, nullptr, 0);
    if (!count)
        throw std::runtime_error("Cannot decode bundled license");
    std::wstring text(count, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, size, text.data(), count);
    return text;
}

class LicenseDialog final : public ModalDialog {
    std::wstring m_text = LicenseText(IDR_MINHOOK_LICENSE) +
                          L"\n\nMaterial Color Utilities\nCopyright Google LLC\n"
                          L"https://github.com/material-foundation/material-color-utilities\n\n" +
                          LicenseText(IDR_MATERIAL_COLORS_LICENSE);
    HWND m_document = nullptr, m_scroll = nullptr;
    controls::PaintBuffer m_page;
    int m_height = 0, m_offset = 0, m_wheel = 0;
    bool m_dirty = true;

    void Create() override {
        m_document =
            controls::CreateScrollPanel(window, IDC_LICENSE_TEXT, theme, this, [](void* context, HDC dc) {
                static_cast<LicenseDialog*>(context)->PaintDocument(dc);
            });
        SetWindowLongPtrW(m_document, GWL_STYLE, GetWindowLongPtrW(m_document, GWL_STYLE) | WS_TABSTOP);
        SetWindowTextW(m_document, m_text.c_str());
        if (!SetWindowSubclass(m_document, DocumentProcedure, 1, 0))
            throw std::runtime_error("Cannot initialize license reader");
        m_scroll = Add(L"SCROLLBAR", L"许可证滚动条", IDC_CONTENT_SCROLL, SBS_VERT);
        controls::AttachScrollBar(m_scroll, theme);
        Button(L"复制全文", IDC_DIALOG_COPY);
        Button(L"关闭", IDOK, true);
    }
    static LRESULT CALLBACK DocumentProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                              UINT_PTR id, DWORD_PTR) {
        if (message == WM_GETDLGCODE)
            return DLGC_WANTARROWS;
        if (message == WM_KEYDOWN) {
            if (wParam == 'C' && GetKeyState(VK_CONTROL) < 0) {
                SendMessageW(GetParent(window), WM_COMMAND, IDC_DIALOG_COPY, 0);
                return 0;
            }
            int command = wParam == VK_DOWN    ? SB_LINEDOWN
                          : wParam == VK_UP    ? SB_LINEUP
                          : wParam == VK_NEXT  ? SB_PAGEDOWN
                          : wParam == VK_PRIOR ? SB_PAGEUP
                          : wParam == VK_HOME  ? SB_TOP
                          : wParam == VK_END   ? SB_BOTTOM
                                               : -1;
            if (command >= 0) {
                SendMessageW(GetParent(window), WM_VSCROLL, command, 0);
                return 0;
            }
        }
        if (message == WM_NCDESTROY)
            RemoveWindowSubclass(window, DocumentProcedure, id);
        return DefSubclassProc(window, message, wParam, lParam);
    }
    void Layout() override {
        auto area = Bounds();
        int pad = theme.Scale(24), inner = theme.Scale(16), bottom = area.bottom - theme.Scale(88);
        Place(IDC_LICENSE_TEXT,
              {pad + inner, theme.Scale(112), area.right - pad - theme.Scale(28), bottom - inner});
        Place(IDC_CONTENT_SCROLL, {area.right - pad - theme.Scale(20), theme.Scale(108),
                                   area.right - pad - theme.Scale(4), bottom - theme.Scale(12)});
        Place(IDC_DIALOG_COPY,
              {pad, area.bottom - theme.Scale(64), pad + theme.Scale(104), area.bottom - pad});
        Place(IDOK, {area.right - pad - theme.Scale(88), area.bottom - theme.Scale(64), area.right - pad,
                     area.bottom - pad});
        RECT bounds{};
        GetClientRect(m_document, &bounds);
        HDC dc = GetDC(m_document);
        m_height = theme.TextHeight(dc, bounds.right, m_text);
        ReleaseDC(m_document, dc);
        SCROLLINFO info{sizeof(info),
                        SIF_RANGE | SIF_PAGE | SIF_POS,
                        0,
                        std::max(0, m_height - 1),
                        static_cast<UINT>(std::max(1L, bounds.bottom)),
                        m_offset,
                        0};
        SetScrollInfo(m_scroll, SB_CTL, &info, TRUE);
        m_offset = GetScrollPos(m_scroll, SB_CTL);
        m_dirty = true;
        controls::InvalidateScrollPanel(m_document);
    }
    void PaintDocument(HDC dc) {
        RECT bounds{};
        GetClientRect(m_document, &bounds);
        auto page = m_page.Ensure(dc, bounds.right, std::max<LONG>(m_height, bounds.bottom));
        if (!page)
            return;
        if (m_dirty) {
            RECT content{0, 0, bounds.right, std::max<LONG>(m_height, bounds.bottom)};
            SetDCBrushColor(page, theme.Colors().Background);
            FillRect(page, &content, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            theme.Text(page, content, m_text, theme.Colors().Muted, Font::BodyMedium,
                       DT_LEFT | DT_TOP | DT_WORDBREAK);
            m_dirty = false;
        }
        BitBlt(dc, 0, 0, bounds.right, bounds.bottom, page, 0, m_offset, SRCCOPY);
    }
    void Paint(HDC dc) override {
        auto area = Bounds();
        theme.Text(dc, Rect(24, 24, 520, 32), L"开源许可", theme.Colors().Text, Font::HeadlineSmall);
        theme.Text(dc, Rect(24, 64, 600, 20), L"MinHook · HDE32 · HDE64 · Material Color Utilities",
                   theme.Colors().Muted, Font::BodyMedium);
        RECT card{theme.Scale(24), theme.Scale(96), area.right - theme.Scale(24),
                  area.bottom - theme.Scale(88)};
        theme.Round(dc, card, theme.Scale(16), theme.Colors().Background, theme.Colors().Background);
    }
    void Scroll(int change) {
        SCROLLINFO info{};
        info.cbSize = sizeof(info);
        info.fMask = SIF_ALL;
        GetScrollInfo(m_scroll, SB_CTL, &info);
        int next = info.nPos;
        switch (change) {
        case SB_LINEUP:
            next -= theme.Scale(40);
            break;
        case SB_LINEDOWN:
            next += theme.Scale(40);
            break;
        case SB_PAGEUP:
            next -= info.nPage;
            break;
        case SB_PAGEDOWN:
            next += info.nPage;
            break;
        case SB_TOP:
            next = 0;
            break;
        case SB_BOTTOM:
            next = info.nMax;
            break;
        case SB_THUMBTRACK:
            next = info.nTrackPos;
            break;
        }
        m_offset = std::clamp(next, 0, std::max(0, info.nMax - static_cast<int>(info.nPage) + 1));
        SetScrollPos(m_scroll, SB_CTL, m_offset, TRUE);
        controls::InvalidateScrollPanel(m_document);
    }
    bool Message(UINT message, WPARAM wParam, LPARAM) override {
        if (message == WM_THEMECHANGED) {
            m_dirty = true;
            controls::InvalidateScrollPanel(m_document);
        }
        if (message == WM_VSCROLL) {
            Scroll(LOWORD(wParam));
            return true;
        }
        if (message == WM_MOUSEWHEEL) {
            m_wheel += GET_WHEEL_DELTA_WPARAM(wParam);
            while (std::abs(m_wheel) >= WHEEL_DELTA) {
                Scroll(m_wheel > 0 ? SB_LINEUP : SB_LINEDOWN);
                m_wheel += m_wheel > 0 ? -WHEEL_DELTA : WHEEL_DELTA;
            }
            return true;
        }
        return false;
    }
    void Command(int id, int notification) override {
        if (id != IDC_DIALOG_COPY) {
            ModalDialog::Command(id, notification);
            return;
        }
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (m_text.size() + 1) * sizeof(wchar_t));
        auto* data = memory ? GlobalLock(memory) : nullptr;
        if (!data) {
            if (memory)
                GlobalFree(memory);
            return;
        }
        std::memcpy(data, m_text.c_str(), (m_text.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(memory);
        bool copied = false;
        if (OpenClipboard(window)) {
            copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory);
            CloseClipboard();
        }
        if (!copied)
            GlobalFree(memory);
        SetDlgItemTextW(window, IDC_DIALOG_COPY, copied ? L"已复制" : L"复制失败");
    }
};
}
void ShowLicenses(HWND owner) {
    LicenseDialog{}.Run(owner, L"开源许可", 680, 660);
}
}
