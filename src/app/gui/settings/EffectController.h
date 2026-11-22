#pragma once

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <windows.h>

namespace glass::gui {

class EffectController {
public:
    enum class Action { Apply, Disable, Update, UpdateElevated };
    enum class Recovery { None, Restart, Elevate };
    struct Result {
        bool success;
        std::wstring message;
        Recovery recovery = Recovery::None;
    };
    explicit EffectController(std::filesystem::path executable);
    ~EffectController();
    bool Busy() const;
    void Begin(Action action, HWND owner = nullptr);
    std::optional<Result> Poll();

private:
    std::filesystem::path m_executable;
    std::thread m_worker;
    std::mutex m_mutex;
    std::optional<Result> m_result;
};

}
