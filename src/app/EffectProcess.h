#pragma once
#include <filesystem>
#include <windows.h>
namespace glass {
enum class EffectState { Stopped, Pending, Ready };
EffectState ReadEffectState();
enum class EffectCommand { Enable, Disable, Update };
void RunEffectProcess(const std::filesystem::path& directory, EffectCommand command, HWND owner = nullptr,
                      bool elevated = false);
} // namespace glass
