#pragma once
#include <functional>
#include <cstdint>
#include <vector>
#include <windows.h>
namespace glass {
struct UiRoute {
    HWND window;
    DWORD threadId;
    UINT actionMessage;
    bool Alive() const;
};
namespace UiTasks {
void Register(HWND window, UINT actionMessage);
void Remove(HWND window);
std::vector<UiRoute> Routes();
HRESULT Post(DWORD threadId, std::function<void()> action);
void Dispatch(HWND window, std::uintptr_t id);
} // namespace UiTasks
} // namespace glass
