#include "AppContainer.h"
#include "Handle.h"
#include <sddl.h>
#include <vector>

namespace glass {

HRESULT AppContainerSid(DWORD processId, std::wstring& sid) {
    sid.clear();
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId));
    HANDLE raw = nullptr;
    if (!process || !OpenProcessToken(process.Get(), TOKEN_QUERY, &raw))
        return HRESULT_FROM_WIN32(GetLastError());
    Handle token(raw);
    DWORD active = 0, size = 0;
    if (!GetTokenInformation(token.Get(), TokenIsAppContainer, &active, sizeof(active), &size))
        return HRESULT_FROM_WIN32(GetLastError());
    if (!active)
        return S_FALSE;
    GetTokenInformation(token.Get(), TokenAppContainerSid, nullptr, 0, &size);
    std::vector<BYTE> buffer(size);
    if (!GetTokenInformation(token.Get(), TokenAppContainerSid, buffer.data(), size, &size))
        return HRESULT_FROM_WIN32(GetLastError());
    LPWSTR text = nullptr;
    if (!ConvertSidToStringSidW(
            reinterpret_cast<TOKEN_APPCONTAINER_INFORMATION*>(buffer.data())->TokenAppContainer, &text))
        return HRESULT_FROM_WIN32(GetLastError());
    sid = text;
    LocalFree(text);
    return S_OK;
}

}
