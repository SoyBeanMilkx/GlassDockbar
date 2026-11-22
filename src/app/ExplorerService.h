#pragma once

#include "utils/Handle.h"
#include <CornerSettings.h>
#include <GlassSettings.h>
#include <filesystem>
#include <thread>

namespace glass {

class ExplorerService {
public:
    ~ExplorerService();
    HRESULT Start(const std::filesystem::path& module, const GlassSettings& glass = {},
                  const CornerSettings& corners = {});
    void RequestStop();
    void Wait();
    HRESULT Stop();
    static bool IsRunning();
    static HRESULT Disable();

private:
    Handle m_stop;
    std::thread m_thread;
    HRESULT m_result = S_OK;
};

}
