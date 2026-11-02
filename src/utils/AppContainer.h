#pragma once
#include <string>
#include <windows.h>

namespace glass {

HRESULT AppContainerSid(DWORD processId, std::wstring& sid);

}
