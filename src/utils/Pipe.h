#pragma once

#include "Handle.h"
#include <Protocol.h>

namespace glass {

HRESULT Exchange(DWORD processId, const Request& request, Response& response, bool* connected = nullptr,
                 DWORD responseTimeout = 15000);
Handle CreateControlPipe(DWORD processId);
HRESULT Transfer(HANDLE pipe, void* data, DWORD size, bool write, DWORD timeout = 5000);

}
