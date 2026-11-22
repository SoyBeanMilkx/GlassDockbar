#pragma once
#include <filesystem>
#include <string>
#include <windows.h>

namespace glass::diag {

HRESULT PrepareHost(DWORD process) noexcept;
void InitializeService() noexcept;
HRESULT DetailedMode(bool enabled) noexcept;
bool DetailedMode() noexcept;
std::filesystem::path ExportReport();
std::string Environment();

}
