#pragma once
#include <filesystem>
#include <windows.h>

namespace glass::diag {

inline constexpr LONG ControlVersion = 1;
struct ControlData {
    LONG version = ControlVersion;
    LONG reserved = 0;
    alignas(8) volatile LONG64 detailedUntil = 0;
};

std::filesystem::path Directory();
std::filesystem::path HostDirectory(DWORD process);

class Control {
public:
    Control() = default;
    ~Control();
    Control(const Control&) = delete;
    Control& operator=(const Control&) = delete;
    bool Open(bool writable = false) noexcept;
    bool Detailed() const noexcept;
    bool SetDetailed(bool enabled) noexcept;

private:
    HANDLE m_mapping = nullptr;
    ControlData* m_data = nullptr;
    bool m_writable = false;
};

}
