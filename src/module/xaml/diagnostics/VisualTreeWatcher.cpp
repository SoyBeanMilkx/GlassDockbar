#include "VisualTreeWatcher.h"
#include "module/UiSession.h"
#include "utils/Logging.h"

namespace glass {

HRESULT VisualTreeWatcher::QueryInterface(REFIID id, void** value) {
    if (!value) {
        return E_POINTER;
    }
    *value = nullptr;
    if (id == IID_IUnknown || id == __uuidof(IVisualTreeServiceCallback) ||
        id == __uuidof(IVisualTreeServiceCallback2)) {
        *value = static_cast<IVisualTreeServiceCallback2*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

ULONG VisualTreeWatcher::Release() {
    ULONG count = --m_references;
    if (!count) {
        delete this;
    }
    return count;
}

HRESULT VisualTreeWatcher::OnVisualTreeChange(ParentChildRelation relation, VisualElement element,
                                              VisualMutationType mutation) {
    try {
        UiSession::Current().OnTreeChange(m_diagnostics.Get(), relation, element, mutation);
        return S_OK;
    } catch (...) {
        Log(L"Visual tree callback failed", E_FAIL);
        return E_FAIL;
    }
}

HRESULT VisualTreeWatcher::OnElementStateChanged(InstanceHandle, VisualElementState, LPCWSTR) {
    return S_OK;
}

} // namespace glass
