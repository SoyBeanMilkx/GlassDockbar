#pragma once
#include "utils/Handle.h"
#include "ExplorerSession.h"
#include <string>
#include <system_error>

namespace glass {
class ReadySignal {
public:
    explicit ReadySignal(bool publishSession = true)
        : m_process(CreateEventW(nullptr, TRUE, FALSE, Name(GetCurrentProcessId()).c_str())),
          m_session(publishSession ? CreateEventW(nullptr, TRUE, FALSE, SessionObjectName(L"Ready").c_str())
                                   : nullptr) {
        if (!m_process || (publishSession && !m_session))
            throw std::system_error(GetLastError(), std::system_category(), "Create readiness signal");
        Set(false);
    }
    ~ReadySignal() {
        Set(false);
    }
    void Set(bool ready) {
        for (auto event : {m_process.Get(), m_session.Get()}) {
            if (!event)
                continue;
            if (ready)
                SetEvent(event);
            else
                ResetEvent(event);
        }
    }
    static bool IsReady(DWORD processId = 0) {
        auto name = processId ? Name(processId) : SessionObjectName(L"Ready");
        Handle event(OpenEventW(SYNCHRONIZE, FALSE, name.c_str()));
        return event && WaitForSingleObject(event.Get(), 0) == WAIT_OBJECT_0;
    }

private:
    static std::wstring Name(DWORD id) {
        return SessionObjectName((L"Ready." + std::to_wstring(id)).c_str());
    }
    Handle m_process, m_session;
};
} // namespace glass
