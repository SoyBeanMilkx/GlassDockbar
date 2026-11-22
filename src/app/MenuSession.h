#pragma once
#include <CornerSettings.h>
#include <GlassSettings.h>
#include <filesystem>
#include <windows.h>

namespace glass {
class MenuSession {
public:
    ~MenuSession();
    HRESULT Start(DWORD explorer, const std::filesystem::path& module, const GlassSettings& glass = {},
                  const CornerSettings& corners = {});
    HRESULT Stop();
    static HRESULT Disable();

private:
    HWND m_desktop = nullptr;
    DWORD m_process = 0;
};
}
