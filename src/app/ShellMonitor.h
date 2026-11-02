#pragma once
#include "utils/Handle.h"
#include <Protocol.h>
#include <filesystem>
#include <thread>
#include <vector>

namespace glass {

std::vector<DWORD> ShellHosts();

class ShellMonitor {
public:
    ~ShellMonitor();
    HRESULT Start(const std::filesystem::path& module, const Request& request);
    void Stop();

private:
    Handle m_stop;
    std::thread m_thread;
};

} // namespace glass
