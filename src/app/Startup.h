#pragma once
#include <filesystem>
#include <windows.h>

namespace glass::startup {

enum class Registration { Missing, Current, DisabledByWindows, OtherCommand };

LSTATUS Read(const std::filesystem::path& executable, Registration& registration);
LSTATUS SetEnabled(const std::filesystem::path& executable, bool enabled);

}
