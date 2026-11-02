#pragma once

#include "utils/Handle.h"
#include <GlassSettings.h>
#include <filesystem>
#include <thread>

namespace glass {

class ExplorerService {
public:
    ~ExplorerService();
    HRESULT Start(const std::filesystem::path& module, const GlassSettings& glass = {});
    void RequestStop();
    void Wait();
    void Stop();
    static bool IsRunning();
    static HRESULT Disable();

private:
    Handle m_stop;
    std::thread m_thread;
};

}
