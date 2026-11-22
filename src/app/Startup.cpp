#include "Startup.h"

namespace glass::startup {
namespace {
constexpr wchar_t Run[] = LR"(Software\Microsoft\Windows\CurrentVersion\Run)";
constexpr wchar_t Approved[] = LR"(Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run)";
constexpr wchar_t Name[] = L"GlassDockbar";
constexpr size_t MaxCommand = 260;

std::wstring Command(const std::filesystem::path& executable) {
    return L"\"" + executable.native() + L"\" --enable";
}

bool Missing(LSTATUS status) {
    return status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND;
}

bool DisabledByWindows() {
    // StartupApproved is shell-owned. Recognize known disabled records for display only.
    DWORD record[3]{}, bytes = sizeof(record);
    return RegGetValueW(HKEY_CURRENT_USER, Approved, Name, RRF_RT_REG_BINARY, nullptr, record, &bytes) ==
               ERROR_SUCCESS &&
           bytes == sizeof(record) && (record[0] == 3 || record[0] == 7);
}
}

LSTATUS Read(const std::filesystem::path& executable, Registration& registration) {
    wchar_t stored[MaxCommand + 1]{};
    DWORD bytes = sizeof(stored);
    auto status =
        RegGetValueW(HKEY_CURRENT_USER, Run, Name, RRF_RT_REG_SZ | RRF_NOEXPAND, nullptr, stored, &bytes);
    registration = Registration::Missing;
    if (Missing(status))
        return ERROR_SUCCESS;
    if (status == ERROR_MORE_DATA || status == ERROR_UNSUPPORTED_TYPE) {
        registration = Registration::OtherCommand;
        return ERROR_SUCCESS;
    }
    if (status != ERROR_SUCCESS)
        return status;

    auto expected = Command(executable);
    if (bytes != (expected.size() + 1) * sizeof(wchar_t) ||
        CompareStringOrdinal(stored, -1, expected.c_str(), -1, TRUE) != CSTR_EQUAL)
        registration = Registration::OtherCommand;
    else
        registration = DisabledByWindows() ? Registration::DisabledByWindows : Registration::Current;
    return ERROR_SUCCESS;
}

LSTATUS SetEnabled(const std::filesystem::path& executable, bool enabled) {
    if (!enabled) {
        auto status = RegDeleteKeyValueW(HKEY_CURRENT_USER, Run, Name);
        return Missing(status) ? ERROR_SUCCESS : status;
    }
    auto command = Command(executable);
    if (command.size() > MaxCommand)
        return ERROR_FILENAME_EXCED_RANGE;
    return RegSetKeyValueW(HKEY_CURRENT_USER, Run, Name, REG_SZ, command.c_str(),
                           static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
}
}
