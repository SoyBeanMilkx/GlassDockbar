#pragma once
#include <filesystem>
#include <string>
#include <windows.h>

namespace glass {
HRESULT DescribeModuleUsers(const std::filesystem::path& directory, std::wstring& description);
HRESULT UpdateModules(const std::filesystem::path& directory);
}
