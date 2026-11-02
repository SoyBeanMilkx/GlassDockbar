#include "HookManager.h"
#include "utils/Logging.h"
#include <MinHook.h>

namespace glass {

HookManager::~HookManager() {
    if (FAILED(Disable())) {
        Log(L"Hook cleanup failed", E_FAIL);
    }
}

HRESULT HookManager::Add(void* target, void* replacement, void** original) {
    if (!target || !replacement || !original) {
        return E_INVALIDARG;
    }
    if (!m_initialized) {
        if (MH_Initialize() != MH_OK) {
            return E_FAIL;
        }
        m_initialized = true;
    }
    if (MH_CreateHook(target, replacement, original) != MH_OK) {
        return E_FAIL;
    }
    m_targets.push_back(target);
    if (MH_EnableHook(target) != MH_OK) {
        return E_FAIL;
    }
    return S_OK;
}

HRESULT HookManager::Disable() {
    HRESULT result = S_OK;
    for (auto it = m_targets.rbegin(); it != m_targets.rend(); ++it) {
        MH_STATUS status = MH_DisableHook(*it);
        if (status != MH_OK && status != MH_ERROR_DISABLED) {
            result = E_FAIL;
        }
        if (MH_RemoveHook(*it) != MH_OK) {
            result = E_FAIL;
        }
    }
    if (SUCCEEDED(result)) {
        m_targets.clear();
        if (m_initialized && MH_Uninitialize() != MH_OK) {
            return E_FAIL;
        }
        m_initialized = false;
    }
    return result;
}

}
