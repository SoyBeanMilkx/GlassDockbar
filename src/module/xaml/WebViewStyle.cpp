#define ____FIReference_1_boolean_INTERFACE_DEFINED__
#include "WebViewStyle.h"
#include "utils/Logging.h"
#include <windows.foundation.h>
#include <winstring.h>

namespace glass {

struct SearchWebView : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_CoreWebView2(IInspectable **) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CoreWebView2Controller(IInspectable **) = 0;
    virtual HRESULT STDMETHODCALLTYPE EnsureCoreWebView2Async(IInspectable **) = 0;
    virtual HRESULT STDMETHODCALLTYPE ExecuteScriptAsync(HSTRING, IInspectable **) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Source(IInspectable **) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Source(IInspectable *) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CanGoForward(BYTE *) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CanGoForward(BYTE) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CanGoBack(BYTE *) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CanGoBack(BYTE) = 0;
    virtual HRESULT STDMETHODCALLTYPE Reload() = 0;
    virtual HRESULT STDMETHODCALLTYPE GoForward() = 0;
    virtual HRESULT STDMETHODCALLTYPE GoBack() = 0;
    virtual HRESULT STDMETHODCALLTYPE NavigateToString(HSTRING) = 0;
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;
    virtual HRESULT STDMETHODCALLTYPE add_NavigationCompleted(IUnknown *, INT64 *) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_NavigationCompleted(INT64) = 0;
};

class WebScriptCompleted final : public ABI::Windows::Foundation::IAsyncOperationCompletedHandler<HSTRING> {
  public:
    explicit WebScriptCompleted(const wchar_t *action) : m_action(action) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **value) override {
        if (!value)
            return E_POINTER;
        *value = nullptr;
        if (id != IID_IUnknown &&
            id != __uuidof(ABI::Windows::Foundation::IAsyncOperationCompletedHandler<HSTRING>))
            return E_NOINTERFACE;
        *value = static_cast<ABI::Windows::Foundation::IAsyncOperationCompletedHandler<HSTRING> *>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_references; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG count = --m_references;
        if (!count)
            delete this;
        return count;
    }
    HRESULT STDMETHODCALLTYPE Invoke(ABI::Windows::Foundation::IAsyncOperation<HSTRING> *operation,
                                     AsyncStatus) noexcept override {
        HSTRING result = nullptr;
        HRESULT hr = operation->GetResults(&result);
        if (SUCCEEDED(hr) && std::wstring_view(WindowsGetStringRawBuffer(result, nullptr)) != L"true")
            hr = E_FAIL;
        WindowsDeleteString(result);
        Log(m_action, hr);
        return S_OK;
    }

  private:
    std::atomic<ULONG> m_references{1};
    const wchar_t *m_action;
};

namespace {
constexpr IID WebViewId{0x59c47e46, 0xcc96, 0x525f, {0xa1, 0x7c, 0x2c, 0x21, 0x3f, 0x98, 0x84, 0x47}};
constexpr IID NavigationId{0xc7e65ce2, 0xfad5, 0x5e3b, {0x9c, 0x58, 0x18, 0x6c, 0xa8, 0xc1, 0xdd, 0x57}};
constexpr wchar_t RemoveStyle[] = LR"((()=>{
    document.getElementById('glassdockbar-search-style')?.remove();
    return document.getElementById('glassdockbar-search-style') === null;
})())";

bool SearchDocument(SearchWebView *view) {
    ComPtr<IInspectable> source;
    ComPtr<ABI::Windows::Foundation::IUriRuntimeClass> uri;
    if (FAILED(view->get_Source(source.GetAddressOf())) || !source || FAILED(source.As(&uri)))
        return false;
    HSTRING text = nullptr;
    if (FAILED(uri->get_AbsoluteUri(&text)))
        return false;
    std::wstring value = WindowsGetStringRawBuffer(text, nullptr);
    WindowsDeleteString(text);
    return value == L"https://www.bing.com/WS/Init" ||
           value == L"https://searchapp.bundleassets.example/desktop/2.html";
}

std::wstring Quote(std::wstring_view text) {
    std::wstring result = L"\"";
    for (wchar_t c : text) {
        if (c == L'\\' || c == L'"')
            result += L'\\';
        if (c == L'\n')
            result += L"\\n";
        else if (c == L'\r')
            result += L"\\r";
        else
            result += c;
    }
    return result + L'"';
}
}

WebViewStyle::~WebViewStyle() {
    HRESULT hr = Restore();
    if (FAILED(hr))
        Log(L"Cannot restore search web background", hr);
}

bool WebViewStyle::Supports(IInspectable *object) {
    ComPtr<SearchWebView> view;
    return object &&
           SUCCEEDED(object->QueryInterface(WebViewId, reinterpret_cast<void **>(view.GetAddressOf())));
}

HRESULT WebViewStyle::Attach(IInspectable *object, std::wstring css) {
    HRESULT hr = Restore();
    if (FAILED(hr))
        return hr;
    ComPtr<SearchWebView> view;
    hr = object->QueryInterface(WebViewId, reinterpret_cast<void **>(view.GetAddressOf()));
    ComPtr<IWeakReferenceSource> weak;
    if (SUCCEEDED(hr))
        hr = view.As(&weak);
    if (SUCCEEDED(hr))
        hr = weak->GetWeakReference(m_source.GetAddressOf());
    if (FAILED(hr))
        return hr;
    m_css = std::move(css);
    m_callback = std::make_shared<CallbackState>(CallbackState{[this] {
        HRESULT result = Apply();
        if (FAILED(result))
            Log(L"Cannot update search web background", result);
        return S_OK;
    }});
    ComPtr<Callback> callback;
    callback.Attach(new Callback(NavigationId, m_callback));
    hr = view->add_NavigationCompleted(callback.Get(), &m_navigation);
    m_subscribed = SUCCEEDED(hr);
    if (SUCCEEDED(hr))
        hr = Apply();
    return hr;
}

HRESULT WebViewStyle::Script(const std::wstring &script, const wchar_t *action) {
    ComPtr<IInspectable> object;
    HRESULT hr = m_source ? m_source->Resolve(WebViewId, object.GetAddressOf()) : S_FALSE;
    if (FAILED(hr) || !object)
        return hr;
    auto *view = static_cast<SearchWebView *>(object.Get());
    if (!SearchDocument(view))
        return S_FALSE;
    HSTRING code = nullptr;
    hr = WindowsCreateString(script.c_str(), static_cast<UINT32>(script.size()), &code);
    ComPtr<IInspectable> operation;
    if (SUCCEEDED(hr))
        hr = view->ExecuteScriptAsync(code, operation.GetAddressOf());
    WindowsDeleteString(code);
    ComPtr<ABI::Windows::Foundation::IAsyncOperation<HSTRING>> pending;
    if (SUCCEEDED(hr))
        hr = operation.As(&pending);
    if (SUCCEEDED(hr)) {
        ComPtr<WebScriptCompleted> completed;
        completed.Attach(new WebScriptCompleted(action));
        hr = pending->put_Completed(completed.Get());
    }
    return hr;
}

HRESULT WebViewStyle::Apply() {
    return Script(L"(()=>{const id='glassdockbar-search-style';let s=document.getElementById(id);"
                  L"if(!s){s=document.createElement('style');s.id=id;(document.head||document."
                  L"documentElement).appendChild(s);}"
                  L"s.textContent=" +
                      Quote(m_css) + L";return s.sheet!==null;})()",
                  L"Search web style applied");
}

HRESULT WebViewStyle::Restore() {
    if (m_callback)
        m_callback->action = {};
    HRESULT hr = S_OK;
    if (m_source) {
        ComPtr<IInspectable> object;
        if (SUCCEEDED(m_source->Resolve(WebViewId, object.GetAddressOf())) && object) {
            if (m_subscribed)
                hr = static_cast<SearchWebView *>(object.Get())->remove_NavigationCompleted(m_navigation);
            HRESULT cleared = Script(RemoveStyle, L"Search web style restored");
            if (FAILED(cleared))
                hr = cleared;
        }
    }
    m_source.Reset();
    m_callback.reset();
    m_css.clear();
    m_subscribed = false;
    m_navigation = 0;
    return hr;
}

}
