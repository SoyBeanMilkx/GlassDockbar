#pragma once
#include "utils/FileHash.h"
#include <filesystem>
#include <windows.h>

namespace glass {

HRESULT ModuleFileDigest(const std::filesystem::path& source, FileDigest& digest);
HRESULT PrepareModuleFile(DWORD processId, const std::filesystem::path& source,
                          std::filesystem::path& target);

}
