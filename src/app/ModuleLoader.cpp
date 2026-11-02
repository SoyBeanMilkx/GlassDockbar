#include "ModuleLoader.h"
#include "ModuleFile.h"
#include "utils/FileHash.h"
#include "utils/Pipe.h"
#include <Protocol.h>
#include <bit>
#include <xamlom.h>

namespace glass {

HRESULT EnsureModule(DWORD processId, const std::filesystem::path& path, HANDLE stopEvent) {
    Response response;
    bool connected = false;
    HRESULT probe = Exchange(processId, Request{}, response, &connected);
    if (SUCCEEDED(probe)) {
        FileDigest expected{};
        HRESULT hr = ModuleFileDigest(path, expected);
        if (FAILED(hr))
            return hr;
        return expected == response.moduleDigest ? S_OK : HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    }
    // A busy or suspended module is already loaded; never create another diagnostic session.
    if (connected || (probe != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) &&
                      probe != HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)))
        return probe;
    std::filesystem::path accessible;
    HRESULT prepared = PrepareModuleFile(processId, path, accessible);
    if (FAILED(prepared))
        return prepared;
    FileDigest expected{};
    prepared = HashFile(accessible, expected);
    if (FAILED(prepared))
        return prepared;
    HMODULE xaml = LoadLibraryExW(L"Windows.UI.Xaml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!xaml) {
        return HRESULT_FROM_WIN32(GetLastError());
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
    if (FAILED(result)) {
        return result;
    }
    ULONGLONG deadline = GetTickCount64() + 15000;
    do {
        if (SUCCEEDED(Exchange(processId, Request{}, response))) {
            return expected == response.moduleDigest ? S_OK : HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
        }
        if (WaitForSingleObject(stopEvent, 100) == WAIT_OBJECT_0) {
            return HRESULT_FROM_WIN32(ERROR_CANCELLED);
        }
    } while (GetTickCount64() < deadline);
    return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
}

}
