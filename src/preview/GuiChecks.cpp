#include "app/gui/EffectController.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <windows.h>

namespace fs = std::filesystem;
using glass::gui::EffectController;

namespace {
void Require(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
}

struct Fixture {
    fs::path path = fs::temp_directory_path() / (L"GlassGuiChecks-" + std::to_wstring(GetCurrentProcessId()) +
                                                 L"-" + std::to_wstring(GetTickCount64()));
    Fixture() {
        Require(fs::create_directory(path), "Create isolated controller fixture");
        wchar_t executable[32768]{};
        Require(GetModuleFileNameW(nullptr, executable, std::size(executable)), "Locate fixture executable");
        fs::copy_file(executable, path / L"GlassDockbar.exe");
    }
    ~Fixture() {
        std::ofstream(path / L"stop") << 1;
        for (unsigned attempt = 0; attempt < 100; ++attempt) {
            std::error_code error;
            fs::remove(path / L"GlassDockbar.exe", error);
            if (!error)
                break;
            Sleep(20);
        }
        for (const auto* name : {L"stop", L"running", L"fail", L"gui-enable.log", L"gui-disable.log"}) {
            std::error_code error;
            fs::remove(path / name, error);
        }
        std::error_code error;
        fs::remove(path, error);
    }
};

EffectController::Result Complete(EffectController& controller, EffectController::Action action) {
    controller.Begin(action);
    Require(controller.Busy(), "Controller work is asynchronous");
    ULONGLONG deadline = GetTickCount64() + 10000;
    for (;;) {
        if (auto result = controller.Poll()) {
            Require(!controller.Busy(), "Completed controller work is joined");
            return *result;
        }
        Require(GetTickCount64() < deadline, "Controller fixture timed out");
        Sleep(20);
    }
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 2) {
            auto path = fs::current_path();
            if (fs::exists(path / L"fail")) {
                std::cerr << "simulated request failure\n";
                return 1;
            }
            if (std::string_view(argv[1]) == "--disable") {
                std::ofstream(path / L"stop") << 1;
                return 0;
            }
            Require(std::string_view(argv[1]) == "--enable", "Unexpected fixture command");
            fs::remove(path / L"stop");
            std::ofstream(path / L"running") << 1;
            std::cout << "Ready.\n" << std::flush;
            ULONGLONG deadline = GetTickCount64() + 5000;
            while (!fs::exists(path / L"stop") && GetTickCount64() < deadline)
                Sleep(20);
            fs::remove(path / L"running");
            return 0;
        }
        Fixture fixture;
        EffectController controller(fixture.path, fixture.path);
        Require(Complete(controller, EffectController::Action::Apply).success &&
                    fs::exists(fixture.path / L"running"),
                "Start and wait for controller readiness");
        Require(Complete(controller, EffectController::Action::Disable).success, "Disable controller");
        for (unsigned attempt = 0; attempt < 100 && fs::exists(fixture.path / L"running"); ++attempt)
            Sleep(20);
        Require(!fs::exists(fixture.path / L"running"), "Controller child exits on stop");
        std::ofstream(fixture.path / L"fail") << 1;
        auto failure = Complete(controller, EffectController::Action::Apply);
        Require(!failure.success && failure.message.find(L"simulated request failure") != std::wstring::npos,
                "Report child errors without starting effects");
        std::cout << "PASS: asynchronous GUI enable/disable, readiness, child cleanup and error reporting\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
