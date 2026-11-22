#pragma once
#include <filesystem>
#include <system_error>
#include <windows.h>
namespace glass {
enum class EffectState { Stopped, Pending, Ready };
EffectState ReadEffectState();
enum class EffectCommand { Enable, Disable, Update };
class ProcessError : public std::system_error {
public:
    ProcessError(DWORD code, std::string detail)
        : std::system_error(static_cast<int>(code), std::system_category()), m_detail(std::move(detail)) {}
    const char* what() const noexcept override {
        return m_detail.c_str();
    }

private:
    std::string m_detail;
};
void RunEffectProcess(const std::filesystem::path& executable, EffectCommand command, HWND owner = nullptr,
                      bool elevated = false);
} // namespace glass
