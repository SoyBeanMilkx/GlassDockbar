#include "UiTasks.h"
#include <algorithm>
#include <mutex>
#include <unordered_map>

namespace glass {
bool UiRoute::Alive() const {
    DWORD processId = 0;
    return GetWindowThreadProcessId(window, &processId) == threadId && processId == GetCurrentProcessId();
}
namespace UiTasks {
namespace {
struct Action {
    HWND window;
    std::function<void()> callback;
};
std::mutex mutex;
std::vector<UiRoute> routes;
std::unordered_map<std::uintptr_t, Action> actions;
std::uintptr_t nextAction = 0;
} // namespace
void Register(HWND window, UINT actionMessage) {
    std::lock_guard lock(mutex);
    routes.push_back({window, GetCurrentThreadId(), actionMessage});
}
void Remove(HWND window) {
    std::lock_guard lock(mutex);
    std::erase_if(routes, [=](const auto& route) { return route.window == window; });
    std::erase_if(actions, [=](const auto& entry) { return entry.second.window == window; });
}
std::vector<UiRoute> Routes() {
    std::lock_guard lock(mutex);
    std::erase_if(routes, [](const auto& route) { return !route.Alive(); });
    std::erase_if(actions, [](const auto& entry) {
        return std::none_of(routes.begin(), routes.end(),
                            [&](const auto& route) { return route.window == entry.second.window; });
    });
    return routes;
}
HRESULT Post(DWORD threadId, std::function<void()> action) {
    if (!action)
        return E_INVALIDARG;
    std::lock_guard lock(mutex);
    auto target = std::find_if(routes.begin(), routes.end(), [=](const auto& route) {
        return route.threadId == threadId && route.Alive();
    });
    if (target == routes.end())
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    auto id = ++nextAction;
    actions.emplace(id, Action{target->window, std::move(action)});
    if (!PostMessageW(target->window, target->actionMessage, id, 0)) {
        actions.erase(id);
        return HRESULT_FROM_WIN32(GetLastError());
    }
    return S_OK;
}
void Dispatch(HWND window, std::uintptr_t id) {
    std::function<void()> action;
    {
        std::lock_guard lock(mutex);
        auto found = actions.find(id);
        if (found == actions.end() || found->second.window != window)
            return;
        action = std::move(found->second.callback);
        actions.erase(found);
    }
    action();
}
} // namespace UiTasks
} // namespace glass
