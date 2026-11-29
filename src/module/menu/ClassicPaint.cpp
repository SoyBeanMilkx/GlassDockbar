#include "ClassicPaint.h"
#include <algorithm>
#include <commctrl.h>
#include <utility>
#include <uxtheme.h>

namespace glass::menu {
namespace {
class Buffer {
public:
    Buffer(HDC target, const RECT& area) {
        BP_PAINTPARAMS params{sizeof(params), BPPF_NOCLIP, nullptr, nullptr};
        m_handle = BeginBufferedPaint(target, &area, BPBF_TOPDOWNDIB, &params, &dc);
        if (m_handle)
            GetBufferedPaintBits(m_handle, &bits, &stride);
    }
    ~Buffer() {
        if (m_handle)
            EndBufferedPaint(m_handle, FALSE);
    }
    bool Commit() {
        return m_handle && SUCCEEDED(EndBufferedPaint(std::exchange(m_handle, nullptr), TRUE));
    }
    HDC dc = nullptr;
    RGBQUAD* bits = nullptr;
    int stride = 0;

private:
    HPAINTBUFFER m_handle = nullptr;
};

unsigned Color(RGBQUAD pixel) {
    return RGB(pixel.rgbRed, pixel.rgbGreen, pixel.rgbBlue);
}

unsigned Background(const RGBQUAD* pixels, int stride, int width, int height) {
    unsigned candidate = Color(*pixels);
    int votes = 0;
    for (int y : {height / 4, height / 2, 3 * height / 4}) {
        for (int x = 2; x < width; x += 7) {
            auto sample = Color(pixels[y * stride + x]);
            if (!votes)
                candidate = sample;
            votes += sample == candidate ? 1 : -1;
        }
    }
    return candidate;
}

int Coverage(int value, int base) {
    if (value > base)
        return (255 * (value - base) + 254 - base) / (255 - base);
    return value < base ? (255 * (base - value) + base - 1) / base : 0;
}

void Extract(RGBQUAD* dest, int destStride, const RGBQUAD* src, int srcStride, int width, int height,
             bool selected, const RGBQUAD* underlay, int underlayStride, COLORREF fill = CLR_INVALID) {
    auto base = Background(src, srcStride, width, height);
    const int r = GetRValue(base), g = GetGValue(base), b = GetBValue(base);
    for (int y = 0; y < height; ++y, dest += destStride, src += srcStride) {
        for (int x = 0; x < width; ++x) {
            auto p = src[x];
            if (Color(p) == (underlay ? Color(underlay[y * underlayStride + x]) : fill)) {
                dest[x] = {};
                continue;
            }
            int coverage =
                Color(p) == base
                    ? 0
                    : std::max({Coverage(p.rgbRed, r), Coverage(p.rgbGreen, g), Coverage(p.rgbBlue, b)});
            int clear = (255 - coverage) * (selected ? 193 : 255) / 255;
            dest[x] = {static_cast<BYTE>(p.rgbBlue - b * clear / 255),
                       static_cast<BYTE>(p.rgbGreen - g * clear / 255),
                       static_cast<BYTE>(p.rgbRed - r * clear / 255), static_cast<BYTE>(255 - clear)};
        }
    }
}

void Blend(RGBQUAD* dest, int destStride, const RGBQUAD* ink, int inkStride, int width, int height) {
    for (int y = 0; y < height; ++y, dest += destStride, ink += inkStride) {
        for (int x = 0; x < width; ++x) {
            auto p = ink[x];
            if (!p.rgbReserved)
                continue;
            auto& d = dest[x];
            int clear = 255 - p.rgbReserved;
            d.rgbRed = static_cast<BYTE>(p.rgbRed + d.rgbRed * clear / 255);
            d.rgbGreen = static_cast<BYTE>(p.rgbGreen + d.rgbGreen * clear / 255);
            d.rgbBlue = static_cast<BYTE>(p.rgbBlue + d.rgbBlue * clear / 255);
        }
    }
}
}

bool MenuBounds::Read(HWND popup) {
    RECT area{};
    POINT origin{};
    if (!GetWindowRect(popup, &window) || !GetClientRect(popup, &area) || !ClientToScreen(popup, &origin))
        return false;
    client = {origin.x - window.left, origin.y - window.top};
    size = {area.right, area.bottom};
    return size.cx > 0 && size.cy > 0 && client.x >= 0 && client.y >= 0 &&
           client.x + size.cx <= window.right - window.left &&
           client.y + size.cy <= window.bottom - window.top;
}

bool ClassicPaint::Capture(HWND popup, HMENU menu, HDC target, SIZE size) {
    RECT client{0, 0, size.cx, size.cy};
    Buffer native(target, client), underlay(target, client);
    if (!native.bits || !underlay.bits)
        return false;
    FillRect(underlay.dc, &client, GetSysColorBrush(COLOR_MENU));
    m_backgroundOnly = true;
    SendMessageW(popup, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(underlay.dc), PRF_CLIENT);
    m_backgroundOnly = false;
    FillRect(native.dc, &client, GetSysColorBrush(COLOR_MENU));
    SendMessageW(popup, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(native.dc), PRF_CLIENT);
    GdiFlush();
    int count = GetMenuItemCount(menu);
    if (count <= 0 || !IsWindowVisible(popup))
        return false;
    m_ink.assign(static_cast<size_t>(size.cx) * size.cy, RGBQUAD{});
    bool hasItems = false;
    for (int i = 0; i < count; ++i) {
        RECT item{};
        MENUITEMINFOW info{};
        info.cbSize = sizeof(info);
        info.fMask = MIIM_STATE | MIIM_FTYPE;
        if (!GetMenuItemRect(nullptr, menu, i, &item) || !GetMenuItemInfoW(menu, i, TRUE, &info))
            return false;
        MapWindowPoints(nullptr, popup, reinterpret_cast<POINT*>(&item), 2);
        if (!IntersectRect(&item, &item, &client))
            continue;
        hasItems = true;
        auto backdrop =
            (info.fType & MFT_OWNERDRAW) ? underlay.bits + item.top * underlay.stride + item.left : nullptr;
        Extract(m_ink.data() + item.top * size.cx + item.left, size.cx,
                native.bits + item.top * native.stride + item.left, native.stride, item.right - item.left,
                item.bottom - item.top, !m_pointer && (info.fState & MFS_HILITE), backdrop, underlay.stride);
    }
    return hasItems;
}

bool ClassicPaint::Present(HWND popup, HMENU menu, HBRUSH glass, HDC target) {
    MenuBounds bounds;
    if (m_busy || !glass || !target || !bounds.Read(popup))
        return false;
    m_busy = true;
    struct Reset {
        bool& busy;
        ~Reset() {
            busy = false;
        }
    } reset{m_busy};
    if (m_dirty || bounds.size.cx != m_bounds.size.cx || bounds.size.cy != m_bounds.size.cy) {
        if (!Capture(popup, menu, target, bounds.size))
            return false;
        m_dirty = false;
    }
    m_bounds = bounds;
    RECT area{0, 0, bounds.window.right - bounds.window.left, bounds.window.bottom - bounds.window.top};
    Buffer output(target, area);
    if (!output.bits || !FillRect(output.dc, &area, glass))
        return false;
    GdiFlush();
    Blend(output.bits + bounds.client.y * output.stride + bounds.client.x, output.stride, m_ink.data(),
          bounds.size.cx, bounds.size.cx, bounds.size.cy);
    return output.Commit();
}

LRESULT ClassicPaint::DrawItem(HWND owner, WPARAM argument, DRAWITEMSTRUCT& item, HBRUSH glass) {
    if (m_backgroundOnly)
        return TRUE;
    auto draw = [&](DRAWITEMSTRUCT& request) {
        return DefSubclassProc(owner, WM_DRAWITEM, argument, reinterpret_cast<LPARAM>(&request));
    };
    if (m_busy || !glass)
        return draw(item);
    Invalidate();
    RECT area = item.rcItem;
    int width = area.right - area.left, height = area.bottom - area.top;
    if (width <= 0 || height <= 0 || !(item.itemAction & (ODA_DRAWENTIRE | ODA_SELECT)))
        return draw(item);
    Buffer output(item.hDC, area), native(item.hDC, area);
    if (!output.bits || !native.bits)
        return draw(item);
    POINT origin{area.left, area.top};
    LPtoDP(output.dc, &origin, 1);
    SetBrushOrgEx(output.dc, origin.x - area.left - m_bounds.client.x,
                  origin.y - area.top - m_bounds.client.y, nullptr);
    FillRect(output.dc, &area, glass);
    FillRect(native.dc, &area, GetSysColorBrush(COLOR_MENU));
    auto request = item;
    request.hDC = native.dc;
    auto result = draw(request);
    GdiFlush();
    Extract(native.bits, native.stride, native.bits, native.stride, width, height,
            !m_pointer && !(item.itemState & ODS_HOTLIGHT) && (item.itemState & ODS_SELECTED), nullptr, 0,
            GetSysColor(COLOR_MENU));
    Blend(output.bits, output.stride, native.bits, native.stride, width, height);
    output.Commit();
    return result;
}
}
