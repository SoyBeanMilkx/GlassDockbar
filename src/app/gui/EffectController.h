#pragma once

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace glass::gui {

class EffectController {
public:
    enum class Action { Apply, Disable };
    struct Result {
        bool success;
        std::wstring message;
    };
    explicit EffectController(std::filesystem::path directory, std::filesystem::path logs = {});
    ~EffectController();
    static bool IsRunning();
    bool Busy() const;
    void Begin(Action action);
    std::optional<Result> Poll();

private:
    std::filesystem::path m_directory;
    std::filesystem::path m_logs;
    std::thread m_worker;
    std::mutex m_mutex;
    std::optional<Result> m_result;
};

}
