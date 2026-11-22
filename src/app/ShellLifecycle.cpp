#include "ShellLifecycle.h"
#include "diag/Log.h"
#include "utils/Handle.h"
#include <appmodel.h>
#include <shobjidl.h>
#include <string>
#include <vector>
#include <wrl/client.h>

namespace glass {

HRESULT WakeShellHost(DWORD processId) {
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId));
    if (!process)
        return HRESULT_FROM_WIN32(GetLastError());
    UINT32 length = 0;
    LONG result = GetPackageFullName(process.Get(), &length, nullptr);
    if (result == APPMODEL_ERROR_NO_PACKAGE)
        return S_FALSE;
    if (result != ERROR_INSUFFICIENT_BUFFER)
        return HRESULT_FROM_WIN32(result);
    std::vector<wchar_t> package(length);
    result = GetPackageFullName(process.Get(), &length, package.data());
    if (result != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(result);
    Microsoft::WRL::ComPtr<IPackageDebugSettings> settings;
    HRESULT hr = CoCreateInstance(CLSID_PackageDebugSettings, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(settings.GetAddressOf()));
    PACKAGE_EXECUTION_STATE state = PES_UNKNOWN;
    if (SUCCEEDED(hr))
        hr = settings->GetPackageExecutionState(package.data(), &state);
    if (FAILED(hr) || state != PES_SUSPENDED)
        return hr;
    // Resume only for an explicit lifecycle operation; never disable normal suspension.
    hr = settings->Resume(package.data());
    Log(L"Resume shell host " + std::to_wstring(processId), hr);
    return hr;
}

}
