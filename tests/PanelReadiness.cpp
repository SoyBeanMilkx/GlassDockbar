#include "app/diag/Service.h"
#include "diag/Control.h"
#include "diag/Log.h"
#include "module/UiSession.h"
#include "utils/Pipe.h"
#include <cstdio>
#include <fstream>
#include <future>
#include <stdexcept>

using namespace glass;
namespace {
void Require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

void BusyEndpoint() {
    auto id = GetCurrentProcessId();
    auto server = CreateControlPipe(id);
    Handle occupied(CreateFileW(PipeName(id).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                FILE_FLAG_OVERLAPPED, nullptr));
    Require(server && occupied, "occupy single control pipe instance");
    Response response;
    Require(Exchange(id, Request{}, response) == HRESULT_FROM_WIN32(ERROR_TIMEOUT),
            "connect timeout uses the same retry code as a read timeout");
}

void RoundTrip(Request request, HRESULT expected) {
    auto id = GetCurrentProcessId();
    auto pipe = CreateControlPipe(id);
    Require(bool(pipe), "create local IPC endpoint");
    auto client = std::async(std::launch::async, [id, request] {
        Response response;
        return Exchange(id, request, response);
    });
    Handle connected(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    OVERLAPPED op{};
    op.hEvent = connected.Get();
    if (!ConnectNamedPipe(pipe.Get(), &op) && GetLastError() != ERROR_PIPE_CONNECTED) {
        DWORD bytes = 0;
        Require(GetLastError() == ERROR_IO_PENDING && GetOverlappedResult(pipe.Get(), &op, &bytes, TRUE),
                "accept control request");
    }
    Require(Transfer(pipe.Get(), &request, sizeof(request), false) == S_OK, "read control request");
    auto response = UiSession::Configure(request);
    Require(response.result == S_FALSE && !response.taskbars, "empty panel starts in waiting state");
    response.watching = 1;
    if (FAILED(expected))
        response.result = expected;
    Sleep(120);
    Require(Transfer(pipe.Get(), &response, sizeof(response), true) == S_OK && client.get() == expected,
            "IPC preserves readiness and failure");
}
}

int main() {
    try {
        diag::InitializeService();
        BusyEndpoint();
        Request request;
        request.command = Command::Enable;
        RoundTrip(request, S_FALSE);
        request.command = Command::Observe;
        RoundTrip(request, E_FAIL);
        Require(diag::Flush(), "flush diagnostic events");
        diag::Stop();
        unsigned waiting = 0, errors = 0;
        for (const auto& entry :
             std::filesystem::directory_iterator(diag::HostDirectory(GetCurrentProcessId()))) {
            if (entry.path().extension() != L".jsonl")
                continue;
            std::ifstream file(entry.path());
            for (std::string line; std::getline(file, line);) {
                if (line.find("\"component\":\"ipc\"") == line.npos)
                    continue;
                if (line.find("\"level\":\"error\"") != line.npos &&
                    line.find("\"code\":\"0x80004005\"") != line.npos)
                    ++errors;
                else if (line.find("\"level\":\"info\"") != line.npos &&
                         line.find("\"code\":\"0x00000001\"") != line.npos)
                    ++waiting;
            }
        }
        Require(waiting == 2 && errors == 2,
                "waiting response and span are informational; failures report errors");
    } catch (const std::exception& error) {
        diag::Stop();
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
