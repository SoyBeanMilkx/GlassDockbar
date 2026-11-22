#include "ModuleLoader.h"
#include "ModuleFile.h"
#include "diag/Log.h"
#include "diag/Span.h"
#include "utils/FileHash.h"
#include "utils/Pipe.h"
#include <Protocol.h>
#include <bit>
#include <xamlom.h>

namespace glass {

HRESULT EnsureModule(DWORD processId, const std::filesystem::path& path, HANDLE stopEvent) {
    diag::Activity activity;
    diag::Span span("module", "ensure", processId);
    Response response;
    bool connected = false;
    HRESULT probe = Exchange(processId, Request{}, response, &connected);
    if (SUCCEEDED(probe)) {
        FileDigest expected{};
        HRESULT hr = ModuleFileDigest(path, expected);
        if (FAILED(hr))
            return span.End(hr);
        hr = expected == response.moduleDigest ? S_OK : HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
        if (FAILED(hr))
            diag::Write(diag::Level::Error, "module", "identity.mismatch", diag::Code::HResult(hr),
                        L"expected=" + DigestText(expected) + L" loaded=" +
                            DigestText(response.moduleDigest));
        return span.End(hr);
    }
    // A busy or suspended module is already loaded; never create another diagnostic session.
    if (connected || (probe != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) &&
                      probe != HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)))
        return span.End(probe);
    std::filesystem::path accessible;
    HRESULT prepared = PrepareModuleFile(processId, path, accessible);
    diag::Write(FAILED(prepared) ? diag::Level::Error : diag::Level::Trace, "module", "prepare",
                diag::Code::HResult(prepared), path.filename().wstring());
    if (FAILED(prepared))
        return span.End(prepared);
    FileDigest expected{};
    prepared = HashFile(accessible, expected);
    if (FAILED(prepared))
        return span.End(prepared);
    HMODULE xaml = LoadLibraryExW(L"Windows.UI.Xaml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!xaml) {
        auto hr = HRESULT_FROM_WIN32(GetLastError());
        diag::Write(diag::Level::Error, "module", "xaml.load", diag::Code::HResult(hr));
        return span.End(hr);
    }
    auto initialize = std::bit_cast<decltype(&InitializeXamlDiagnosticsEx)>(
        GetProcAddress(xaml, "InitializeXamlDiagnosticsEx"));
    HRESULT result = HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    if (initialize) {
        for (unsigned i = 1; i <= 10000; ++i) {
            if (WaitForSingleObject(stopEvent, 0) == WAIT_OBJECT_0) {
                result = HRESULT_FROM_WIN32(ERROR_CANCELLED);
                break;
            }
            auto connection = L"VisualDiagConnection" + std::to_wstring(i);
            result = initialize(connection.c_str(), processId, L"", accessible.c_str(), TapClsid, nullptr);
            if (result != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
                break;
            }
        }
    }
    FreeLibrary(xaml);
    diag::Write(FAILED(result) ? diag::Level::Error : diag::Level::Info, "module", "xaml.initialize",
                diag::Code::HResult(result),
                L"target_pid=" + std::to_wstring(processId) + L" expected=" + DigestText(expected));
    if (FAILED(result)) {
        return span.End(result);
    }
    ULONGLONG deadline = GetTickCount64() + 15000;
    do {
        if (SUCCEEDED(Exchange(processId, Request{}, response))) {
            return span.End(expected == response.moduleDigest ? S_OK
                                                              : HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
        }
        if (WaitForSingleObject(stopEvent, 100) == WAIT_OBJECT_0) {
            return span.End(HRESULT_FROM_WIN32(ERROR_CANCELLED));
        }
    } while (GetTickCount64() < deadline);
    return span.End(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
}

}
