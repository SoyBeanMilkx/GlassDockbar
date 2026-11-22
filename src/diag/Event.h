#pragma once
#include <cstdint>
#include <string_view>
#include <windows.h>

namespace glass::diag {

enum class Level : std::uint8_t { Trace, Info, Warning, Error };
enum class CodeKind : std::uint8_t { None, HResult, Win32, Exit };

struct Code {
    CodeKind kind = CodeKind::None;
    std::uint32_t value = 0;
    static Code HResult(HRESULT value) {
        return {CodeKind::HResult, static_cast<std::uint32_t>(value)};
    }
    static Code Win32(DWORD value) {
        return {CodeKind::Win32, value};
    }
    static Code Exit(DWORD value) {
        return {CodeKind::Exit, value};
    }
};

struct Context {
    std::uint64_t operation = 0;
    std::uint64_t parent = 0;
};

struct Record {
    std::uint64_t utc = 0, ticks = 0, sequence = 0;
    Context context;
    DWORD thread = 0;
    Level level = Level::Info;
    Code code;
    char component[48]{};
    char event[72]{};
    wchar_t detail[512]{};
    bool truncated = false;
};

}
