#pragma once

#include <vector>
#include <windows.h>

namespace glass {

class HookManager {
public:
    HookManager() = default;
    ~HookManager();
    HookManager(const HookManager&) = delete;
    HookManager& operator=(const HookManager&) = delete;
    HRESULT Add(void* target, void* replacement, void** original);
    HRESULT Disable();

private:
    bool m_initialized = false;
    std::vector<void*> m_targets;
};

}
