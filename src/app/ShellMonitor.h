#pragma once
#include "utils/Handle.h"
#include <Protocol.h>
#include <filesystem>
#include <thread>

namespace glass {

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
