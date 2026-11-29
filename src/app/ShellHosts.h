#pragma once
#include <vector>
#include <windows.h>

namespace glass {
HRESULT FindShellHosts(std::vector<DWORD>& result, bool includeExplorer);
std::vector<DWORD> ShellHosts();
}
