#define ____FIReference_1_boolean_INTERFACE_DEFINED__
#include "XamlHost.h"
#include <roapi.h>
#include <windows.ui.core.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>
#include <winstring.h>

namespace glass {

struct CoreWindowInterop : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_WindowHandle(HWND* window) = 0;
};
constexpr IID CoreWindowInteropId = {
    0x45d64a29, 0xa63e, 0x4cb6, {0xb4, 0x98, 0x57, 0x81, 0xd2, 0x98, 0xcb, 0x4f}};

HRESULT ResolveXamlHost(const ElementRegistry& elements, const Element& element, XamlHost& host) {
    host = {};
    Element ancestor = element;
    for (unsigned depth = 0; ancestor.Id() && depth < 32; ++depth) {
        ComPtr<IDesktopWindowXamlSourceNative> source;
        if (SUCCEEDED(ancestor.Resolve(IID_PPV_ARGS(source.GetAddressOf()))) &&
            SUCCEEDED(source->get_WindowHandle(&host.island)) && host.island) {
            host.window = GetAncestor(host.island, GA_ROOT);
            break;
        }
        ElementInfo info;
        if (FAILED(ancestor.Describe(info)))
            break;
        ancestor = elements.Get(info.parent);
    }
    if (!host.window) {
        constexpr wchar_t type[] = L"Windows.UI.Core.CoreWindow";
        HSTRING name = nullptr;
        HRESULT hr = WindowsCreateString(type, std::size(type) - 1, &name);
        ComPtr<ABI::Windows::UI::Core::ICoreWindowStatic> factory;
        if (SUCCEEDED(hr))
            hr = RoGetActivationFactory(name, IID_PPV_ARGS(factory.GetAddressOf()));
        WindowsDeleteString(name);
        ComPtr<ABI::Windows::UI::Core::ICoreWindow> core;
        ComPtr<CoreWindowInterop> interop;
        if (SUCCEEDED(hr))
            hr = factory->GetForCurrentThread(core.GetAddressOf());
        if (FAILED(hr) || !core)
            return FAILED(hr) ? hr : S_FALSE;
        hr = core->QueryInterface(CoreWindowInteropId, reinterpret_cast<void**>(interop.GetAddressOf()));
        if (SUCCEEDED(hr))
            hr = interop->get_WindowHandle(&host.window);
        if (FAILED(hr))
            return hr;
        host.island = host.window;
    }
    return host.window && GetWindowThreadProcessId(host.window, nullptr) == GetCurrentThreadId() ? S_OK
                                                                                                 : S_FALSE;
}

}
