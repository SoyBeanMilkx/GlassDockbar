#include "ClassicMenu.h"
#include "ClassicPaint.h"
#include "ClassicPresentation.h"
#include "MenuBrush.h"
#include "diag/Log.h"
#include "material/Appearance.h"
#include "material/PopupStyle.h"
#include <algorithm>
#include <commctrl.h>
#include <uxtheme.h>

namespace glass::menu {
namespace {
UINT SyncMessage() {
    static const UINT message = RegisterWindowMessageW(L"GlassDockbar.ClassicMenu.Sync");
    return message;
}

UINT FrameMessage() {
    static const UINT message = RegisterWindowMessageW(L"GlassDockbar.ClassicMenu.Frame");
    return message;
}

HWND DesktopMenuOwner(HWND desktop) {
    GUITHREADINFO thread{};
    thread.cbSize = sizeof(thread);
    if (!GetGUIThreadInfo(GetCurrentThreadId(), &thread) || !thread.hwndMenuOwner)
        return nullptr;
    HWND owner = thread.hwndMenuOwner;
    HWND root = GetAncestor(owner, GA_ROOT);
    if (root == desktop)
        return owner;
    wchar_t type[32]{};
    if (!GetClassNameW(root, type, ARRAYSIZE(type)) || wcscmp(type, L"WorkerW"))
        return nullptr;
    HWND view = FindWindowExW(root, nullptr, L"SHELLDLL_DefView", nullptr);
    return view && (owner == view || IsChild(view, owner)) ? owner : nullptr;
}
}

struct ClassicMenu::Popup : std::enable_shared_from_this<Popup> {
    Popup(HWND desktop, HWND window, HWND menuOwner)
        : window(window), brush(std::make_shared<MenuBrush>(desktop, window, FrameMessage())),
          presentation(window) {
        if (SetWindowSubclass(menuOwner, Draw, reinterpret_cast<UINT_PTR>(this), 0))
            owner = menuOwner;
        hooked = SetWindowSubclass(window, Paint, reinterpret_cast<UINT_PTR>(this), 0);
    }

    ~Popup() {
        if (owner)
            RemoveWindowSubclass(owner, Draw, reinterpret_cast<UINT_PTR>(this));
        if (hooked) {
            RemoveWindowSubclass(window, Paint, reinterpret_cast<UINT_PTR>(this));
            Restore();
        }
        surface.Stop();
    }

    static LRESULT CALLBACK Paint(HWND window, UINT msg, WPARAM argument, LPARAM data, UINT_PTR id,
                                  DWORD_PTR) {
        auto* popup = reinterpret_cast<Popup*>(id);
        if (msg == WM_NCDESTROY) {
            popup->hooked = false;
            RemoveWindowSubclass(window, Paint, id);
        }
        if (msg == WM_TIMER && popup->presentation.Waiting()) {
            auto keepAlive = popup->shared_from_this();
            if (popup->presentation.Tick(argument)) {
                if (popup->presentation.Native())
                    popup->Restore();
                else if (popup->applied && !popup->paint.Busy())
                    popup->PaintFrame();
                return 0;
            }
        }
        if (popup->applied && !popup->paint.Busy()) {
            if (msg == WM_ERASEBKGND)
                return 1;
            if (msg == WM_PRINT && argument && (data & PRF_NONCLIENT)) {
                auto keepAlive = popup->shared_from_this();
                if (popup->Render(reinterpret_cast<HDC>(argument)))
                    return 0;
            }
            if ((msg == WM_PAINT && !argument) || msg == WM_NCPAINT) {
                auto keepAlive = popup->shared_from_this();
                if (msg == WM_PAINT)
                    popup->paint.Invalidate();
                if (popup->Render()) {
                    if (msg == WM_PAINT)
                        ValidateRect(window, nullptr);
                    return 0;
                }
            }
        }
        return DefSubclassProc(window, msg, argument, data);
    }

    static LRESULT CALLBACK Draw(HWND window, UINT msg, WPARAM argument, LPARAM data, UINT_PTR id,
                                 DWORD_PTR) {
        auto* popup = reinterpret_cast<Popup*>(id);
        if (msg == WM_NCDESTROY) {
            popup->owner = nullptr;
            RemoveWindowSubclass(window, Draw, id);
        }
        if (msg == WM_MENUSELECT && reinterpret_cast<HMENU>(data) == popup->menu)
            popup->paint.Select((HIWORD(argument) & MF_MOUSESELECT) != 0);
        if (msg == WM_DRAWITEM && data && popup->applied) {
            auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(data);
            if (item.CtlType == ODT_MENU && reinterpret_cast<HMENU>(item.hwndItem) == popup->menu) {
                auto keepAlive = popup->shared_from_this();
                return popup->paint.DrawItem(window, argument, item, popup->applied.get());
            }
        }
        return DefSubclassProc(window, msg, argument, data);
    }

    bool Render(HDC destination = nullptr) noexcept {
        HDC dc = destination ? destination : GetWindowDC(window);
        bool rendered = false;
        try {
            rendered = paint.Present(window, menu, applied.get(), dc);
        } catch (...) {
        }
        if (!destination && dc)
            ReleaseDC(window, dc);
        return rendered;
    }

    void Restore() {
        bool redraw = static_cast<bool>(applied);
        applied.reset();
        paint.Invalidate();
        presentation.Restore();
        if (redraw && IsWindowVisible(window))
            RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME);
    }

    void PaintFrame() {
        if (presentation.Waiting() && (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_LAYERED))
            return;
        if (Render())
            presentation.Ready();
        else if (!presentation.Waiting())
            Restore();
    }

    void Present() {
        auto next = brush->Take();
        if (paint.Busy() || presentation.Native())
            return;
        if (FAILED(surface.Status())) {
            Restore();
            return;
        }
        if (!next || !hooked || !owner)
            return;
        applied = std::move(next);
        PaintFrame();
    }

    HWND window;
    HWND owner = nullptr;
    HMENU menu = nullptr;
    std::shared_ptr<MenuBrush> brush;
    material::win32::LiveSurface surface;
    ClassicPaint paint;
    Brush applied;
    ClassicPresentation presentation;
    bool hooked = false;
};

ClassicMenu::ClassicMenu(HWND desktop) : m_desktop(desktop) {
    BufferedPaintInit();
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND window, LPARAM target) -> BOOL {
            if (GetClassLongPtrW(window, GCW_ATOM) == 32768 && IsWindowVisible(window))
                PostMessageW(reinterpret_cast<HWND>(target), SyncMessage(), reinterpret_cast<WPARAM>(window),
                             0);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(desktop));
}
ClassicMenu::~ClassicMenu() {
    m_popups.clear();
    BufferedPaintUnInit();
}

void ClassicMenu::Observe(const CWPSTRUCT& call) {
    if (call.message != WM_WINDOWPOSCHANGING && call.message != WM_WINDOWPOSCHANGED &&
        call.message != WM_DESTROY && call.message != WM_SHOWWINDOW)
        return;
    if (GetClassLongPtrW(call.hwnd, GCW_ATOM) != 32768)
        return;
    bool positioning = call.message == WM_WINDOWPOSCHANGING || call.message == WM_WINDOWPOSCHANGED;
    const auto flags = positioning ? reinterpret_cast<WINDOWPOS*>(call.lParam)->flags : 0;
    if (call.message == WM_WINDOWPOSCHANGING) {
        if ((flags & SWP_SHOWWINDOW) && !IsWindowVisible(call.hwnd) && !m_popups.contains(call.hwnd)) {
            if (auto owner = DesktopMenuOwner(m_desktop)) {
                auto popup = std::make_shared<Popup>(m_desktop, call.hwnd, owner);
                m_popups.emplace(call.hwnd, popup);
                if (popup->hooked && popup->owner)
                    popup->presentation.Begin();
            }
        }
        return;
    }
    if (call.message == WM_DESTROY || (call.message == WM_SHOWWINDOW && !call.wParam) ||
        (flags & SWP_HIDEWINDOW)) {
        m_popups.erase(call.hwnd);
    } else if (call.message == WM_SHOWWINDOW || (flags & SWP_SHOWWINDOW) ||
               (flags & (SWP_NOMOVE | SWP_NOSIZE)) != (SWP_NOMOVE | SWP_NOSIZE)) {
        PostMessageW(m_desktop, SyncMessage(), reinterpret_cast<WPARAM>(call.hwnd), 0);
    }
}

void ClassicMenu::Sync(HWND window) {
    if (GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId() ||
        GetClassLongPtrW(window, GCW_ATOM) != 32768 || !IsWindowVisible(window))
        return;
    HWND owner = DesktopMenuOwner(m_desktop);
    MENUBARINFO bar{};
    bar.cbSize = sizeof(bar);
    if (!owner || !GetMenuBarInfo(window, OBJID_CLIENT, 0, &bar) || !bar.hMenu) {
        m_popups.erase(window);
        return;
    }
    MenuBounds bounds;
    UINT dpi = GetDpiForWindow(window);
    if (!dpi || !bounds.Read(window))
        return;
    material::win32::SurfacePlacement placement{};
    placement.window = window;
    placement.x = -bounds.client.x * 96.0 / dpi;
    placement.y = -bounds.client.y * 96.0 / dpi;
    placement.width = (bounds.window.right - bounds.window.left) * 96.0 / dpi;
    placement.height = (bounds.window.bottom - bounds.window.top) * 96.0 / dpi;
    placement.radius =
        std::min({material::CornerRadius(SurfaceCorner::Menu), placement.width / 2, placement.height / 2});
    placement.opaque = true;
    auto found = m_popups.find(window);
    if (found != m_popups.end() && found->second->menu == bar.hMenu) {
        if (!found->second->presentation.Native())
            found->second->surface.Update(placement, material::PopupStyle());
        return;
    }
    auto popup = found != m_popups.end() && !found->second->menu
                     ? found->second
                     : std::make_shared<Popup>(m_desktop, window, owner);
    m_popups.insert_or_assign(window, popup);
    popup->menu = bar.hMenu;
    if (popup->presentation.Native() || !popup->hooked || !popup->owner)
        return;
    auto hr = popup->surface.Start(
        placement, material::PopupStyle(),
        [desktop = m_desktop, window](HRESULT status) {
            if (FAILED(status))
                Log(L"Classic menu frame", status);
            if (status != S_FALSE)
                PostMessageW(desktop, FrameMessage(), reinterpret_cast<WPARAM>(window), 0);
        },
        popup->brush);
    Log(L"Classic menu surface", hr);
    if (FAILED(hr))
        popup->Restore();
}

bool ClassicMenu::Dispatch(UINT message, WPARAM argument) {
    const auto window = reinterpret_cast<HWND>(argument);
    if (message == SyncMessage())
        Sync(window);
    else if (message == FrameMessage()) {
        if (auto found = m_popups.find(window); found != m_popups.end()) {
            auto popup = found->second;
            popup->Present();
        }
    } else
        return false;
    return true;
}
}
