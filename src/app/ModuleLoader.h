#pragma once

#include <filesystem>
#include <windows.h>

namespace glass {

HRESULT EnsureModule(DWORD processId, const std::filesystem::path& path, HANDLE stopEvent);

}
