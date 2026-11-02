#pragma once
#include <cstdint>
#include <string>
#include <windows.h>

namespace glass::material::win32 {

enum class CaptureCommand : std::uint32_t { Open, Update, Suspend };

struct CaptureRequest {
    CaptureCommand command = CaptureCommand::Open;
    std::uint32_t version = 1;
    std::uint64_t window = 0;
    std::uint64_t wake = 0;
    LUID adapter{};
    RECT region{};
    BOOL sceneChanged = FALSE;
    BOOL matchDisplayRate = FALSE;
};

struct CaptureResponse {
    HRESULT result = S_OK;
    BOOL updated = FALSE;
    std::uint64_t texture = 0;
    std::uint64_t revision = 0;
    std::uint64_t allocations = 0;
    UINT captures = 0;
    float originX = 0, originY = 0;
};

std::wstring CapturePipe(DWORD processId, const std::wstring& container = {});
HRESULT CaptureTransfer(HANDLE pipe, void* buffer, DWORD size, bool write, HANDLE stop, DWORD timeout = 2000);

}
