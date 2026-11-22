#include "Control.h"
#include "utils/Handle.h"
#include "utils/Paths.h"
#include <stdexcept>

namespace glass::diag {

std::filesystem::path Directory() {
    return std::filesystem::path(LogDirectory()) / L"diag";
}
std::filesystem::path HostDirectory(DWORD process) {
    Handle target(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process));
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!target || !GetProcessTimes(target.Get(), &created, &exited, &kernel, &user))
        throw std::runtime_error("Cannot identify diagnostic host");
    auto started = (static_cast<std::uint64_t>(created.dwHighDateTime) << 32) | created.dwLowDateTime;
    return Directory() / (std::to_wstring(process) + L"-" + std::to_wstring(started));
}

Control::~Control() {
    if (m_data)
        UnmapViewOfFile(m_data);
    if (m_mapping)
        CloseHandle(m_mapping);
}

bool Control::Open(bool writable) noexcept {
    if (m_data)
        return !writable || m_writable;
    try {
        auto path = Directory() / L"control.bin";
        Handle file(CreateFileW(path.c_str(), GENERIC_READ | (writable ? GENERIC_WRITE : 0),
                                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                writable ? OPEN_ALWAYS : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!file)
            return false;
        m_mapping = CreateFileMappingW(file.Get(), nullptr, writable ? PAGE_READWRITE : PAGE_READONLY, 0,
                                       sizeof(ControlData), nullptr);
        if (!m_mapping)
            return false;
        m_data = static_cast<ControlData*>(
            MapViewOfFile(m_mapping, writable ? FILE_MAP_WRITE : FILE_MAP_READ, 0, 0, sizeof(ControlData)));
        if (!m_data) {
            CloseHandle(m_mapping);
            m_mapping = nullptr;
            return false;
        }
        m_writable = writable;
        if (writable && m_data->version != ControlVersion) {
            m_data->detailedUntil = 0;
            m_data->version = ControlVersion;
        }
        return m_data->version == ControlVersion;
    } catch (...) {
        return false;
    }
}

bool Control::Detailed() const noexcept {
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    auto time = (static_cast<ULONGLONG>(now.dwHighDateTime) << 32) | now.dwLowDateTime;
    return m_data && m_data->version == ControlVersion &&
           static_cast<ULONGLONG>(m_data->detailedUntil) > time;
}

bool Control::SetDetailed(bool enabled) noexcept {
    if (!Open(true))
        return false;
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    auto time = (static_cast<ULONGLONG>(now.dwHighDateTime) << 32) | now.dwLowDateTime;
    InterlockedExchange64(&m_data->detailedUntil, enabled ? time + 300ULL * 10000000 : 0);
    return FlushViewOfFile(m_data, sizeof(ControlData)) != FALSE;
}

}
