#include "EffectController.h"
#include "app/EffectProcess.h"
#include "app/ModuleUpdate.h"
#include "diag/Log.h"
#include <stdexcept>
#include <system_error>

namespace glass::gui {
namespace {

std::wstring Widen(const char* text) {
    int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    std::wstring value(length ? length : 1, L'\0');
    if (length)
        MultiByteToWideChar(CP_UTF8, 0, text, -1, value.data(), length);
    value.pop_back();
    return value;
}

} // namespace

EffectController::EffectController(std::filesystem::path executable) : m_executable(std::move(executable)) {}

EffectController::~EffectController() {
    if (m_worker.joinable())
        m_worker.join();
}

bool EffectController::Busy() const {
    return m_worker.joinable();
}

void EffectController::Begin(Action action, HWND owner) {
    if (Busy())
        return;
    m_worker = std::thread([this, action, owner, context = diag::NewContext()] {
        diag::Activity activity(context);
        diag::Write(diag::Level::Info, "gui", "effect.begin", {},
                    L"action=" + std::to_wstring(static_cast<unsigned>(action)));
        bool applying = action != Action::Disable;
        bool update = action == Action::Update || action == Action::UpdateElevated;
        Result result{true, applying ? L"配置已保存，效果已启用" : L"效果已停用，系统外观已恢复"};
        bool stopped = false;
        try {
            RunEffectProcess(m_executable, EffectCommand::Disable);
            stopped = true;
            if (update)
                RunEffectProcess(m_executable, EffectCommand::Update, owner,
                                 action == Action::UpdateElevated);
            if (applying)
                RunEffectProcess(m_executable, EffectCommand::Enable);
        } catch (const std::system_error& error) {
            auto code = error.code();
            bool conflict = code == std::error_code(ERROR_REVISION_MISMATCH, std::system_category()) ||
                            code == std::error_code(ERROR_SHARING_VIOLATION, std::system_category());
            if (code == std::error_code(ERROR_TIMEOUT, std::system_category()))
                result = {false, L"效果控制进程响应超时，操作未完成\n" + Widen(error.what())};
            else if (!stopped)
                result = {false, L"停用效果未完成\n" + Widen(error.what())};
            else if (conflict)
                result = update
                             ? Result{false, L"重启更新后仍检测到模块版本或占用冲突\n" + Widen(error.what())}
                             : Result{false, L"系统宿主仍在使用旧版 DLL，需要重启占用进程后更新",
                                      Recovery::Restart};
            else if (code == std::error_code(ERROR_ACCESS_DENIED, std::system_category()) ||
                     code == std::errc::permission_denied) {
                result = {
                    false,
                    L"访问模块文件或进程被拒绝\n" +
                        std::wstring(action == Action::UpdateElevated
                                         ? L"管理员更新仍未完成，请检查程序目录、lib "
                                           L"文件夹的读写权限和文件保护设置\n"
                                         : L"可以授权管理员权限，重试模块更新；设置窗口仍保持普通权限\n") +
                        Widen(error.what()),
                    applying && action != Action::UpdateElevated ? Recovery::Elevate : Recovery::None};
            } else if (code == std::error_code(ERROR_CANCELLED, std::system_category()))
                result = {false, L"已取消管理员授权，未执行提权更新"};
            else if (code == std::error_code(ERROR_NOT_SUPPORTED, std::system_category()))
                result = {false, L"占用者包含当前程序、系统关键进程或其他会话中的进程，无法自动重启\n请关闭"
                                 L"相关程序后重试，详细信息见 logs"};
            else
                result = {false, L"操作未完成：\n" + Widen(error.what())};
            if (result.recovery != Recovery::None || (update && conflict)) {
                std::wstring users;
                auto inspection = DescribeModuleUsers(m_executable.parent_path(), users);
                if (SUCCEEDED(inspection) && !users.empty())
                    result.message += L"\n\n占用进程：\n" + users;
                else if (result.recovery == Recovery::Restart) {
                    result.recovery = inspection == E_ACCESSDENIED ? Recovery::Elevate : Recovery::None;
                    result.message = inspection == E_ACCESSDENIED
                                         ? L"需要管理员权限确认模块占用进程"
                                         : L"尚未找到可重启的模块占用进程\n" + Widen(error.what());
                }
            }
        } catch (const std::exception& error) {
            result = {false, L"操作未完成：\n" + Widen(error.what())};
        } catch (...) {
            result = {false, L"操作未完成，请查看日志后重试"};
        }
        std::lock_guard lock(m_mutex);
        m_result = std::move(result);
    });
}

std::optional<EffectController::Result> EffectController::Poll() {
    std::optional<Result> result;
    {
        std::lock_guard lock(m_mutex);
        result = std::move(m_result);
        m_result.reset();
    }
    if (result)
        m_worker.join();
    return result;
}

} // namespace glass::gui
