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
    HRESULT Stop();

private:
    Handle m_stop;
    std::thread m_thread;
    HRESULT m_result = S_OK;
};

} // namespace glass
