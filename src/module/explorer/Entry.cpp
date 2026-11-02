#include "ExplorerWindow.h"
#include "material/Appearance.h"
#include <ExplorerProtocol.h>
#include "utils/Logging.h"
#include "utils/GlassMessage.h"

extern "C" __declspec(dllexport) LRESULT CALLBACK ExplorerHook(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION) {
        const auto* call = reinterpret_cast<const CWPSTRUCT*>(lParam);
        glass::GlassSettings settings;
        if (call->message == glass::explorer::ControlMessage() && call->wParam == glass::explorer::Enable &&
            glass::ReadGlassPayload(call->lParam, settings)) {
            HMODULE module = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                               reinterpret_cast<LPCWSTR>(&ExplorerHook), &module);
            try {
                glass::material::ConfigureGlass(settings);
                HRESULT hr = glass::explorer::ConfigureWindow(call->hwnd, true);
                glass::Log(L"Explorer material attached", hr);
            } catch (...) {
                glass::Log(L"Explorer attachment failed", E_FAIL);
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(module);
    return TRUE;
}
