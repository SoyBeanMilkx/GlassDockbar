#include "ContextMenus.h"
#include "ClassicMenu.h"
#include "ModernMenu.h"
#include "diag/Log.h"
#include <MenuProtocol.h>
#include <commctrl.h>
#include <utility>

namespace glass::menu {
namespace {
struct Menus {
    Menus(HWND desktop, HMODULE module) : desktop(desktop), module(module), classic(desktop) {}
    HWND desktop;
    HMODULE module;
    ClassicMenu classic;
    HHOOK hook = nullptr;

    ~Menus() {
        if (hook)
            UnhookWindowsHookEx(hook);
        modern::Stop();
    }
};

thread_local Menus* current = nullptr;

LRESULT CALLBACK Observe(int code, WPARAM argument, LPARAM data) {
    if (code == HC_ACTION && current) {
        try {
            const auto& call = *reinterpret_cast<const CWPSTRUCT*>(data);
            current->classic.Observe(call);
            if (call.message == WM_WINDOWPOSCHANGING &&
                (reinterpret_cast<const WINDOWPOS*>(call.lParam)->flags & SWP_SHOWWINDOW)) {
                modern::Opening(current->desktop, current->module, call.hwnd);
            }
        } catch (...) {
            Log(L"Context menu observation failed", E_FAIL);
        }
    }
    return CallNextHookEx(nullptr, code, argument, data);
}

LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM argument, LPARAM data, UINT_PTR id, DWORD_PTR) {
    try {
        if ((message == ControlMessage() && !argument) || message == WM_NCDESTROY) {
            RemovePropW(window, WindowProperty);
            RemoveWindowSubclass(window, Procedure, id);
            delete std::exchange(current, nullptr);
            if (message != WM_NCDESTROY)
                return S_OK;
        }
        if (current && (current->classic.Dispatch(message, argument) || modern::Dispatch(message, argument)))
            return 0;
    } catch (...) {
        Log(L"Context menu update failed", E_FAIL);
    }
    return DefSubclassProc(window, message, argument, data);
}
}

HRESULT Attach(HWND desktop, HMODULE module) {
    if (current)
        return S_OK;
    if (GetWindowThreadProcessId(desktop, nullptr) != GetCurrentThreadId())
        return RPC_E_WRONG_THREAD;
    auto menus = std::make_unique<Menus>(desktop, module);
    menus->hook = SetWindowsHookExW(WH_CALLWNDPROC, Observe, module, GetCurrentThreadId());
    if (!menus->hook)
        return HRESULT_FROM_WIN32(GetLastError());
    if (!SetWindowSubclass(desktop, Procedure, reinterpret_cast<UINT_PTR>(&Procedure), 0))
        return E_FAIL;
    if (!SetPropW(desktop, WindowProperty, reinterpret_cast<HANDLE>(1))) {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        RemoveWindowSubclass(desktop, Procedure, reinterpret_cast<UINT_PTR>(&Procedure));
        return hr;
    }
    current = menus.release();
    HRESULT hr = modern::Start(desktop, module);
    if (FAILED(hr))
        Log(L"Modern context menu connection", hr);
    return S_OK;
}
}
