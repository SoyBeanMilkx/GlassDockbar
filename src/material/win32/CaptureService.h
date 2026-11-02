#pragma once
#include <memory>
#include <string>
#include <windows.h>

namespace glass::material::win32 {

class CaptureService {
public:
    CaptureService();
    ~CaptureService();
    HRESULT Start(DWORD processId, const std::wstring& container);
    void Stop();

private:
    struct State;
    std::unique_ptr<State> m_state;
};

}
