#pragma once

#include "Callback.h"
#include <weakreference.h>

namespace glass {

class WebViewStyle {
  public:
    ~WebViewStyle();
    static bool Supports(IInspectable *object);
    HRESULT Attach(IInspectable *object, std::wstring css);
    HRESULT Restore();

  private:
    HRESULT Apply();
    HRESULT Script(const std::wstring &script, const wchar_t *action);
    ComPtr<IWeakReference> m_source;
    std::shared_ptr<CallbackState> m_callback;
    std::wstring m_css;
    INT64 m_navigation = 0;
    bool m_subscribed = false;
};

}
