#include "app/ExplorerService.h"
#include "app/ModuleLoader.h"
#include "app/ModuleFile.h"
#include "utils/FileHash.h"
#include "utils/Pipe.h"
#include <cstdio>
#include <barrier>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {

void Require(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
}

std::filesystem::path Executable() {
    wchar_t path[32768]{};
    Require(GetModuleFileNameW(nullptr, path, std::size(path)) != 0, "Read check executable path");
    return path;
}

void CheckExistingModule(HRESULT result, bool matching = true) {
    using namespace glass;
    FileDigest digest{};
    Require(SUCCEEDED(HashFile(Executable(), digest)), "Hash check executable");
    FileDigest nativePath{};
    Require(SUCCEEDED(HashFile(Executable().c_str(), nativePath)) && nativePath == digest,
            "Native string paths must never bind to the HANDLE hashing function");
    auto pipe = CreateControlPipe(GetCurrentProcessId());
    Require(static_cast<bool>(pipe), "Create simulated module pipe");
    std::thread server([&] {
        Handle ready(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        OVERLAPPED operation{};
        operation.hEvent = ready.Get();
        BOOL connected = ConnectNamedPipe(pipe.Get(), &operation);
        DWORD error = connected ? ERROR_SUCCESS : GetLastError();
        if (error == ERROR_IO_PENDING) {
            DWORD count = 0;
            connected = GetOverlappedResult(pipe.Get(), &operation, &count, TRUE);
        } else
            connected = connected || error == ERROR_PIPE_CONNECTED;
        if (!connected)
            return;
        Request request;
        if (SUCCEEDED(Transfer(pipe.Get(), &request, sizeof(request), false))) {
            Response response;
            response.result = result;
            response.moduleDigest = digest;
            if (!matching)
                response.moduleDigest[0] ^= 1;
            Transfer(pipe.Get(), &response, sizeof(response), true);
        }
        DisconnectNamedPipe(pipe.Get());
    });
    HRESULT actual = EnsureModule(GetCurrentProcessId(), Executable(), nullptr);
    server.join();
    HRESULT expected = SUCCEEDED(result) && !matching ? HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH) : result;
    Require(actual == expected, "Existing module errors and identity mismatches must not reinject");
}

void CheckStaging() {
    using namespace glass;
    auto source = std::filesystem::temp_directory_path() /
                  (L"GlassStageCheck." + std::to_wstring(GetCurrentProcessId()) + L".dll");
    auto content = "first-" + std::to_string(GetTickCount64());
    std::ofstream(source, std::ios::binary) << content;
    auto timestamp = std::filesystem::last_write_time(source);
    std::filesystem::path first, second, repeated;
    std::array<std::filesystem::path, 4> paths;
    std::array<HRESULT, 4> results{};
    std::barrier ready(4);
    std::vector<std::thread> workers;
    for (unsigned i = 0; i < paths.size(); ++i) {
        workers.emplace_back([&, i] {
            ready.arrive_and_wait();
            results[i] = PrepareModuleFile(GetCurrentProcessId(), source, paths[i]);
        });
    }
    for (auto& worker : workers)
        worker.join();
    first = paths.front();
    for (unsigned i = 0; i < paths.size(); ++i)
        Require(SUCCEEDED(results[i]) && paths[i] == first, "Concurrent staging publishes one complete image");
    Require(first != source, "Native modules must also use immutable paths");
    content[0] = 'X';
    std::ofstream(source, std::ios::binary) << content;
    std::filesystem::last_write_time(source, timestamp);
    Require(SUCCEEDED(PrepareModuleFile(GetCurrentProcessId(), source, second)), "Stage replaced module");
    Require(first != second, "Equal timestamp and size must not alias different contents");
    Require(SUCCEEDED(PrepareModuleFile(GetCurrentProcessId(), source, repeated)) && repeated == second,
            "Identical module contents reuse their immutable path");
    FileDigest original{}, changed{};
    Require(SUCCEEDED(HashFile(first, original)) && SUCCEEDED(HashFile(second, changed)) && original != changed,
            "A replacement must preserve the old module image");
    std::filesystem::remove(source);
    std::filesystem::remove(first);
    std::filesystem::remove(second);
    std::puts("PASS: concurrent immutable staging and same-path, same-size, same-timestamp replacement");
}
}

int main() {
    try {
        for (HRESULT result : {S_OK, HRESULT_FROM_WIN32(ERROR_TIMEOUT),
                               HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND), E_ACCESSDENIED, E_FAIL})
            CheckExistingModule(result);
        CheckExistingModule(S_OK, false);
        CheckStaging();
        if (!glass::ExplorerService::IsRunning()) {
            glass::ExplorerService service;
            Require(FAILED(service.Start(L"missing-explorer-check-module.dll")),
                    "Missing Explorer module fails");
            Require(FAILED(service.Start(L"missing-explorer-check-module.dll")),
                    "Failed startup releases its single-instance marker");
            service.Stop();
            service.Stop();
            std::puts("PASS: Explorer failed startup releases ownership");
        }
        std::puts("PASS: live module errors never reinject");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        return 1;
    }
}
