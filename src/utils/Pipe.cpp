#include "Pipe.h"
#include "AppContainer.h"
#include "diag/Span.h"
#include <sddl.h>
#include <vector>

namespace glass {
namespace {

std::wstring ControlPipeName(DWORD processId, const std::wstring& sid) {
    auto name = PipeName(processId);
    if (sid.empty())
        return name;
    auto leaf = name.substr(name.find_last_of(L'\\') + 1);
    if (processId == GetCurrentProcessId())
        return L"\\\\.\\pipe\\LOCAL\\" + leaf;
    DWORD session = 0;
    if (!ProcessIdToSessionId(processId, &session))
        return {};
    return L"\\\\.\\pipe\\Sessions\\" + std::to_wstring(session) + L"\\AppContainerNamedObjects\\" + sid +
           L"\\" + leaf;
}

DWORD OpenControlPipe(const std::wstring& name, Handle& pipe) {
    auto deadline = GetTickCount64() + 1000;
    for (auto now = GetTickCount64(); now < deadline; now = GetTickCount64()) {
        if (!WaitNamedPipeW(name.c_str(), static_cast<DWORD>(deadline - now)))
            return GetLastError();
        pipe.Reset(CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                               FILE_FLAG_OVERLAPPED, nullptr));
        if (pipe)
            return ERROR_SUCCESS;
        DWORD error = GetLastError();
        if (error != ERROR_PIPE_BUSY)
            return error;
    }
    return ERROR_SEM_TIMEOUT;
}

}

HRESULT Transfer(HANDLE pipe, void* data, DWORD size, bool write, DWORD timeout) {
    Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!event) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    OVERLAPPED operation{};
    operation.hEvent = event.Get();
    DWORD count = 0;
    BOOL done = write ? WriteFile(pipe, data, size, &count, &operation)
                      : ReadFile(pipe, data, size, &count, &operation);
    if (!done) {
        DWORD error = GetLastError();
        if (error != ERROR_IO_PENDING) {
            return HRESULT_FROM_WIN32(error);
        }
        DWORD wait = WaitForSingleObject(event.Get(), timeout);
        if (wait != WAIT_OBJECT_0) {
            DWORD reason = wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError();
            CancelIoEx(pipe, &operation);
            GetOverlappedResult(pipe, &operation, &count, TRUE);
            return HRESULT_FROM_WIN32(reason);
        }
        if (!GetOverlappedResult(pipe, &operation, &count, FALSE)) {
            return HRESULT_FROM_WIN32(GetLastError());
        }
    }
    return count == size ? S_OK : HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);
}

HRESULT Exchange(DWORD processId, const Request& request, Response& response, bool* connected,
                 DWORD responseTimeout) {
    diag::Activity activity;
    diag::Span span("ipc", "exchange", processId);
    if (connected)
        *connected = false;
    std::wstring sid;
    HRESULT identity = AppContainerSid(processId, sid);
    if (FAILED(identity))
        return span.End(identity);
    auto name = ControlPipeName(processId, sid);
    Handle pipe;
    DWORD error = OpenControlPipe(name, pipe);
    if (error != ERROR_SUCCESS) {
        bool missing = (request.command == Command::Status || request.command == Command::Disable) &&
                       (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND);
        auto level = missing ? diag::Level::Trace : diag::Level::Warning;
        if (diag::Enabled(level))
            diag::Write(level, "ipc", "connect", diag::Code::HResult(HRESULT_FROM_WIN32(error)),
                        L"target_pid=" + std::to_wstring(processId));
        if (error == ERROR_SEM_TIMEOUT)
            error = ERROR_TIMEOUT;
        return span.End(HRESULT_FROM_WIN32(error), missing);
    }
    ULONG serverId = 0;
    if (!GetNamedPipeServerProcessId(pipe.Get(), &serverId) || serverId != processId) {
        return span.End(E_ACCESSDENIED);
    }
    if (connected)
        *connected = true;
    Request copy = request;
    copy.operation = diag::Current().operation;
    copy.parent = diag::Current().parent;
    HRESULT result = Transfer(pipe.Get(), &copy, sizeof(copy), true);
    if (SUCCEEDED(result)) {
        result = Transfer(pipe.Get(), &response, sizeof(response), false, responseTimeout);
    }
    if (SUCCEEDED(result) && response.magic != ProtocolMagic) {
        return span.End(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
    }
    result = FAILED(result) ? result : response.result;
    if (request.command != Command::Status || FAILED(result))
        diag::Write(FAILED(result) ? diag::Level::Error : diag::Level::Info, "ipc", "response",
                    diag::Code::HResult(result),
                    L"target_pid=" + std::to_wstring(processId) + L" command=" +
                        std::to_wstring(static_cast<unsigned>(request.command)) + L" protocol=" +
                        std::to_wstring(ProtocolVersion));
    return span.End(result);
}

Handle CreateControlPipe(DWORD processId) {
    Handle token;
    HANDLE rawToken = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &rawToken)) {
        return Handle();
    }
    token.Reset(rawToken);
    DWORD size = 0;
    GetTokenInformation(token.Get(), TokenUser, nullptr, 0, &size);
    std::vector<BYTE> buffer(size);
    if (!GetTokenInformation(token.Get(), TokenUser, buffer.data(), size, &size)) {
        return Handle();
    }
    LPWSTR sid = nullptr;
    if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid, &sid)) {
        return Handle();
    }
    std::wstring sddl = L"D:P(A;;GA;;;SY)(A;;GA;;;" + std::wstring(sid) + L")";
    LocalFree(sid);
    std::wstring container;
    HRESULT identity = AppContainerSid(processId, container);
    if (FAILED(identity)) {
        SetLastError(HRESULT_CODE(identity));
        return Handle();
    }
    if (!container.empty())
        sddl += L"(A;;GA;;;" + container + L")";
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &descriptor,
                                                              nullptr)) {
        return Handle();
    }
    SECURITY_ATTRIBUTES security{sizeof(security), descriptor, FALSE};
    Handle pipe(
        CreateNamedPipeW(ControlPipeName(processId, container).c_str(),
                         PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                         PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                         1, 4096, 4096, 0, &security));
    DWORD error = GetLastError();
    LocalFree(descriptor);
    SetLastError(error);
    return pipe;
}

}
