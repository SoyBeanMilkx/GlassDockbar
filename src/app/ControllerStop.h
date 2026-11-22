#pragma once
#include "utils/Handle.h"
#include <string>

namespace glass {

class ControllerStop {
public:
    HRESULT Publish(const std::wstring& scope);
    HANDLE Event() const {
        return m_event.Get();
    }
    static HRESULT Request(const std::wstring& scope, HRESULT& controllerResult, DWORD timeout = 30000);

private:
    Handle m_owner;
    Handle m_event;
};
}
