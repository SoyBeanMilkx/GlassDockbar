#include "NativeBackground.h"
#include "AlphaText.h"
#include "ScrollBarPaint.h"
#include "module/hooks/HookManager.h"
#include "utils/Logging.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <dwmapi.h>
#include <mutex>
#include <unordered_map>
#include <uxtheme.h>
#include <vsstyle.h>

namespace glass::explorer {
namespace {

struct Source {
    bool dark;
    DWORD backdrop = 4;
    BOOL hostBackdrop = TRUE;
    MARGINS margins{};
};
std::mutex sourcesMutex;
std::unordered_map<HWND, Source> sources;
std::atomic<unsigned> sourceCount{0};
thread_local std::array<HWND, 32> painting{};
thread_local unsigned paintDepth = 0;
thread_local bool copying = false;
thread_local std::unordered_map<HDC, HWND> buffers;
decltype(&BeginPaint) beginPaint;
decltype(&EndPaint) endPaint;
decltype(&CreateCompatibleDC) createDC;
decltype(&DeleteDC) deleteDC;
decltype(&FillRect) fillRect;
decltype(&PatBlt) patBlt;
decltype(&ExtTextOutW) textOut;
decltype(&DrawThemeBackground) drawTheme;
decltype(&DrawThemeBackgroundEx) drawThemeEx;
decltype(&DwmExtendFrameIntoClientArea) extendFrame;
decltype(&DwmSetWindowAttribute) setAttribute;

HWND WindowOf(HDC dc) {
    if (HWND window = WindowFromDC(dc))
        return window;
    if (auto entry = buffers.find(dc); entry != buffers.end())
        return entry->second;
    return paintDepth ? painting[std::min<unsigned>(paintDepth, painting.size()) - 1] : nullptr;
}

bool Replace(HDC dc, const RECT* rect, COLORREF color, bool force = false) {
    if (copying || !rect || rect->right <= rect->left || rect->bottom <= rect->top)
        return false;
    HWND window = WindowOf(dc);
    if (!window)
        return false;
    Source source;
    {
        std::lock_guard lock(sourcesMutex);
        auto found = sources.find(GetAncestor(window, GA_ROOT));
        if (found == sources.end())
            return false;
        source = found->second;
    }
    int low = std::min({GetRValue(color), GetGValue(color), GetBValue(color)});
    int high = std::max({GetRValue(color), GetGValue(color), GetBValue(color)});
    if (!force && (color == CLR_INVALID || high - low > 3 || (source.dark ? high > 40 : low < 240)))
        return false;
    copying = true;
    bool painted = fillRect(dc, rect, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH))) != 0;
    copying = false;
    return painted;
}

COLORREF ColorOf(HDC dc, HBRUSH brush) {
    auto value = reinterpret_cast<ULONG_PTR>(brush);
    if (value && value <= COLOR_MENUBAR + 1)
        return GetSysColor(static_cast<int>(value - 1));
    if (brush == GetStockObject(DC_BRUSH))
        return GetDCBrushColor(dc);
    LOGBRUSH data{};
    return GetObjectW(brush, sizeof(data), &data) == sizeof(data) && data.lbStyle == BS_SOLID ? data.lbColor
                                                                                              : CLR_INVALID;
}

HDC WINAPI Begin(HWND window, PAINTSTRUCT* paint) {
    if (paintDepth < painting.size())
        painting[paintDepth] = window;
    ++paintDepth;
    HDC dc = beginPaint(window, paint);
    if (!dc)
        --paintDepth;
    return dc;
}

BOOL WINAPI End(HWND window, const PAINTSTRUCT* paint) {
    BOOL result = endPaint(window, paint);
    if (paintDepth)
        --paintDepth;
    return result;
}

HDC WINAPI CreateDC(HDC source) {
    HDC dc = createDC(source);
    if (dc && source && sourceCount.load(std::memory_order_relaxed)) {
        if (HWND window = WindowOf(source)) {
            try {
                std::lock_guard lock(sourcesMutex);
                if (sources.contains(GetAncestor(window, GA_ROOT)))
                    buffers.insert_or_assign(dc, window);
            } catch (...) {
            }
        }
    }
    return dc;
}

BOOL WINAPI Delete(HDC dc) {
    buffers.erase(dc);
    return deleteDC(dc);
}

int WINAPI Fill(HDC dc, const RECT* rect, HBRUSH brush) {
    if (!sourceCount.load(std::memory_order_relaxed))
        return fillRect(dc, rect, brush);
    auto color = ColorOf(dc, brush);
    return color != CLR_INVALID && Replace(dc, rect, color) ? 1 : fillRect(dc, rect, brush);
}

BOOL WINAPI Pattern(HDC dc, int x, int y, int width, int height, DWORD operation) {
    if (!sourceCount.load(std::memory_order_relaxed))
        return patBlt(dc, x, y, width, height, operation);
    RECT rect{x, y, x + width, y + height};
    if (operation == PATCOPY &&
        Replace(dc, &rect, ColorOf(dc, static_cast<HBRUSH>(GetCurrentObject(dc, OBJ_BRUSH)))))
        return TRUE;
    return patBlt(dc, x, y, width, height, operation);
}

BOOL WINAPI Text(HDC dc, int x, int y, UINT options, const RECT* rect, LPCWSTR text, UINT count,
                 const INT* spacing) {
    if (copying || !sourceCount.load(std::memory_order_relaxed))
        return textOut(dc, x, y, options, rect, text, count, spacing);
    bool active;
    {
        std::lock_guard lock(sourcesMutex);
        active = sources.contains(GetAncestor(WindowOf(dc), GA_ROOT));
    }
    if (!active)
        return textOut(dc, x, y, options, rect, text, count, spacing);
    if ((options & ETO_OPAQUE) && rect) {
        if (!Replace(dc, rect, GetBkColor(dc))) {
            HBRUSH brush = CreateSolidBrush(GetBkColor(dc));
            fillRect(dc, rect, brush);
            DeleteObject(brush);
        }
    }
    copying = true;
    BOOL result = DrawAlphaText(textOut, dc, x, y, options & ~ETO_OPAQUE, rect, text, count, spacing);
    copying = false;
    return result;
}

HRESULT WINAPI Extend(HWND window, const MARGINS* margins) {
    if (!sourceCount.load(std::memory_order_relaxed))
        return extendFrame(window, margins);
    bool active = false;
    {
        std::lock_guard lock(sourcesMutex);
        auto found = sources.find(window);
        if (found != sources.end() && margins) {
            found->second.margins = *margins;
            active = true;
        }
    }
    MARGINS glass{-1, -1, -1, -1};
    return extendFrame(window, active ? &glass : margins);
}

HRESULT WINAPI Attribute(HWND window, DWORD attribute, LPCVOID value, DWORD size) {
    if (!sourceCount.load(std::memory_order_relaxed))
        return setAttribute(window, attribute, value, size);
    DWORD replacement = 0;
    bool replace = false;
    if (value && size == sizeof(DWORD) && (attribute == 17 || attribute == 38)) {
        std::lock_guard lock(sourcesMutex);
        auto found = sources.find(window);
        if (found != sources.end()) {
            if (attribute == 38)
                found->second.backdrop = *static_cast<const DWORD*>(value);
            else
                found->second.hostBackdrop = *static_cast<const BOOL*>(value);
            replacement = attribute == 38 ? 1 : 0;
            replace = true;
        }
    }
    return setAttribute(window, attribute, replace ? &replacement : value, size);
}

bool ThemeBackground(HTHEME theme, HDC dc, int part, int state, const RECT* rect, const RECT* clip) {
    if (!rect || !sourceCount.load(std::memory_order_relaxed))
        return false;
    HWND window = WindowOf(dc);
    bool dark = false;
    {
        std::lock_guard lock(sourcesMutex);
        auto source = sources.find(GetAncestor(window, GA_ROOT));
        if (source == sources.end())
            return false;
        dark = source->second.dark;
    }
    wchar_t type[64]{};
    using ThemeClass = HRESULT(WINAPI*)(HTHEME, LPWSTR, int);
    static auto themeClass =
        std::bit_cast<ThemeClass>(GetProcAddress(GetModuleHandleW(L"uxtheme.dll"), MAKEINTRESOURCEA(74)));
    if (!themeClass || FAILED(themeClass(theme, type, std::size(type)))) {
        GetClassNameW(window, type, std::size(type));
        if (wcscmp(type, L"SysHeader32"))
            return false;
        wcscpy_s(type, L"Header");
    }
    bool scrollBar = !_wcsicmp(type, L"ScrollBar");
    bool background =
        scrollBar ||
        (!wcscmp(type, L"Header") &&
         (part == 0 || (part >= HP_HEADERITEM && part <= HP_HEADERITEMRIGHT && state % 3 == 1))) ||
        (!wcscmp(type, L"PreviewPane") && (part == 3 || part == 4));
    if (!background)
        return false;
    int saved = SaveDC(dc);
    if (!saved)
        return false;
    if (clip)
        IntersectClipRect(dc, clip->left, clip->top, clip->right, clip->bottom);
    bool result = scrollBar ? PaintScrollBar(dc, part, state, *rect, GetDpiForWindow(window), dark)
                            : Replace(dc, rect, 0, true);
    RestoreDC(dc, saved);
    return result;
}

HRESULT WINAPI Theme(HTHEME theme, HDC dc, int part, int state, const RECT* rect, const RECT* clip) {
    return ThemeBackground(theme, dc, part, state, rect, clip)
               ? S_OK
               : drawTheme(theme, dc, part, state, rect, clip);
}

HRESULT WINAPI ThemeEx(HTHEME theme, HDC dc, int part, int state, const RECT* rect, const DTBGOPTS* options) {
    const RECT* clip = options && (options->dwFlags & DTBG_CLIPRECT) ? &options->rcClip : nullptr;
    return (!options || !(options->dwFlags & ~DTBG_CLIPRECT)) &&
                   ThemeBackground(theme, dc, part, state, rect, clip)
               ? S_OK
               : drawThemeEx(theme, dc, part, state, rect, options);
}

}

HRESULT InstallNativeBackground() {
    static auto* hooks = new HookManager;
    static HRESULT result = [&] {
        HRESULT hr = S_OK;
        auto add = [&](auto target, auto replacement, auto& original) {
            if (SUCCEEDED(hr))
                hr = hooks->Add(reinterpret_cast<void*>(target), reinterpret_cast<void*>(replacement),
                                reinterpret_cast<void**>(&original));
        };
        add(&BeginPaint, &Begin, beginPaint);
        add(&EndPaint, &End, endPaint);
        add(&CreateCompatibleDC, &CreateDC, createDC);
        add(&DeleteDC, &Delete, deleteDC);
        add(&FillRect, &Fill, fillRect);
        add(&PatBlt, &Pattern, patBlt);
        add(&ExtTextOutW, &Text, textOut);
        add(&DrawThemeBackground, &Theme, drawTheme);
        add(&DrawThemeBackgroundEx, &ThemeEx, drawThemeEx);
        add(&DwmExtendFrameIntoClientArea, &Extend, extendFrame);
        add(&DwmSetWindowAttribute, &Attribute, setAttribute);
        if (FAILED(hr))
            hooks->Disable();
        return hr;
    }();
    return result;
}

HRESULT BindNativeBackground(HWND window, bool dark) {
    {
        std::lock_guard lock(sourcesMutex);
        if (auto found = sources.find(window); found != sources.end()) {
            found->second.dark = dark;
            return S_OK;
        }
    }
    Source source{dark};
    DwmGetWindowAttribute(window, 38, &source.backdrop, sizeof(source.backdrop));
    DwmGetWindowAttribute(window, 17, &source.hostBackdrop, sizeof(source.hostBackdrop));
    {
        std::lock_guard lock(sourcesMutex);
        sources.emplace(window, source);
        sourceCount.store(static_cast<unsigned>(sources.size()), std::memory_order_relaxed);
    }
    DWORD none = 1;
    BOOL disabled = FALSE;
    HRESULT hr = setAttribute(window, 38, &none, sizeof(none));
    if (SUCCEEDED(hr))
        hr = setAttribute(window, 17, &disabled, sizeof(disabled));
    MARGINS margins{-1, -1, -1, -1};
    if (SUCCEEDED(hr))
        hr = extendFrame(window, &margins);
    HRGN region = CreateRectRgn(0, 0, -1, -1);
    DWM_BLURBEHIND blur{DWM_BB_ENABLE | DWM_BB_BLURREGION, TRUE, region, FALSE};
    if (SUCCEEDED(hr))
        hr = region ? DwmEnableBlurBehindWindow(window, &blur) : E_OUTOFMEMORY;
    DeleteObject(region);
    if (FAILED(hr))
        UnbindNativeBackground(window);
    return hr;
}

void UnbindNativeBackground(HWND window) {
    Source source{};
    {
        std::lock_guard lock(sourcesMutex);
        auto found = sources.find(window);
        if (found == sources.end())
            return;
        source = found->second;
        sources.erase(found);
        sourceCount.store(static_cast<unsigned>(sources.size()), std::memory_order_relaxed);
    }
    extendFrame(window, &source.margins);
    DWM_BLURBEHIND blur{DWM_BB_ENABLE, FALSE, nullptr, FALSE};
    DwmEnableBlurBehindWindow(window, &blur);
    setAttribute(window, 38, &source.backdrop, sizeof(source.backdrop));
    setAttribute(window, 17, &source.hostBackdrop, sizeof(source.hostBackdrop));
    SendMessageW(window, WM_DWMCOMPOSITIONCHANGED, 0, 0);
}

}
