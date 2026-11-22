#include "MenuSession.h"
#include "BundleResources.h"
#include "ModuleFile.h"
#include "utils/GlassMessage.h"
#include <MenuProtocol.h>
#include <bit>

namespace glass {
namespace {
HRESULT DisableMenu(HWND window) {
    if (!window || !GetPropW(window, menu::WindowProperty))
        return S_OK;
    DWORD_PTR result = 0;
    if (!SendMessageTimeoutW(window, menu::ControlMessage(), 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 5000,
                             &result))
        return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    return static_cast<HRESULT>(result);
}
}

MenuSession::~MenuSession() {
    Stop();
}

HRESULT MenuSession::Start(DWORD explorer, const std::filesystem::path& path, const GlassSettings& glass,
                           const CornerSettings& corners) {
    if (!glass.IsValid() || !corners.IsValid())
        return E_INVALIDARG;
    Stop();
    HWND desktop = FindWindowW(L"Progman", nullptr);
    DWORD process = 0;
    DWORD thread = GetWindowThreadProcessId(desktop, &process);
    if (!thread || process != explorer)
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    HRESULT restored = DisableMenu(desktop);
    if (FAILED(restored))
        return restored;
    if (!GetPropW(desktop, menu::WindowProperty)) {
        std::filesystem::path staged;
        HRESULT prepared = PrepareModuleFile(explorer, path.parent_path() / ExplorerModuleName, staged);
        if (FAILED(prepared))
            return prepared;
        prepared = PrepareModuleFile(explorer, path, staged);
        if (FAILED(prepared))
            return prepared;
        HMODULE module = LoadLibraryW(staged.c_str());
        if (!module)
            return HRESULT_FROM_WIN32(GetLastError());
        auto callback = std::bit_cast<HOOKPROC>(GetProcAddress(module, "MenuHook"));
        HHOOK hook = callback ? SetWindowsHookExW(WH_CALLWNDPROC, callback, module, thread) : nullptr;
        HRESULT hr = hook ? S_OK : HRESULT_FROM_WIN32(GetLastError());
        DWORD_PTR result = 0;
        if (hook) {
            if (!SendMessageTimeoutW(desktop, CornerMessage(), 0, CornerPayload(corners),
                                     SMTO_ABORTIFHUNG | SMTO_BLOCK, 5000, &result) ||
                !SendMessageTimeoutW(desktop, menu::ControlMessage(), GlassCommand(1, glass),
                                     GlassPayload(glass), SMTO_ABORTIFHUNG | SMTO_BLOCK, 5000, &result))
                hr = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
            UnhookWindowsHookEx(hook);
        }
        FreeLibrary(module);
        if (FAILED(hr))
            return hr;
        if (!GetPropW(desktop, menu::WindowProperty))
            return E_FAIL;
    }
    m_desktop = desktop;
    m_process = process;
    return S_OK;
}

HRESULT MenuSession::Stop() {
    HRESULT hr = S_OK;
    DWORD process = 0;
    if (m_desktop && GetWindowThreadProcessId(m_desktop, &process) && process == m_process)
        hr = DisableMenu(m_desktop);
    m_desktop = nullptr;
    m_process = 0;
    return hr;
}

HRESULT MenuSession::Disable() {
    return DisableMenu(FindWindowW(L"Progman", nullptr));
}
}
