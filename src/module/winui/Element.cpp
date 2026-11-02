#include "Element.h"
#include <iterator>
#include <bit>
#include <roapi.h>
#include <winstring.h>

namespace glass::winui {
HRESULT Factory(const wchar_t* type, REFIID id, void** value) {
    *value = nullptr;
    HSTRING name = nullptr;
    HRESULT hr = WindowsCreateString(type, static_cast<UINT32>(wcslen(type)), &name);
    if (SUCCEEDED(hr))
        hr = RoGetActivationFactory(name, id, value);
    WindowsDeleteString(name);
    return hr;
}

HRESULT Geometry(IInspectable* element, HWND& host, abi::Rect& bounds) {
    host = nullptr;
    bounds = {};
    ComPtr<abi::IFrameworkElement> frame;
    ComPtr<abi::IUIElement> ui;
    HRESULT hr = Query(element, abi::IFrameworkElementId, frame);
    if (SUCCEEDED(hr))
        hr = Query(element, abi::IUIElementId, ui);
    double width = 0, height = 0;
    if (SUCCEEDED(hr))
        hr = frame->get_ActualWidth(&width);
    if (SUCCEEDED(hr))
        hr = frame->get_ActualHeight(&height);
    ComPtr<IInspectable> root, transform;
    if (SUCCEEDED(hr))
        hr = ui->get_XamlRoot(reinterpret_cast<void**>(root.GetAddressOf()));
    if (FAILED(hr) || !root || width <= 0 || height <= 0)
        return FAILED(hr) ? hr : S_FALSE;
    ComPtr<abi::IXamlRoot2> root2;
    ComPtr<abi::IXamlRoot3> root3;
    ComPtr<abi::IContentIslandEnvironment> environment;
    ComPtr<abi::IContentCoordinateConverter> converter;
    if (SUCCEEDED(hr))
        hr = Query(root.Get(), abi::IXamlRoot2Id, root2);
    if (SUCCEEDED(hr))
        hr = Query(root.Get(), abi::IXamlRoot3Id, root3);
    if (SUCCEEDED(hr))
        hr = root2->get_ContentIslandEnvironment(reinterpret_cast<void**>(environment.GetAddressOf()));
    if (SUCCEEDED(hr))
        hr = root3->get_CoordinateConverter(reinterpret_cast<void**>(converter.GetAddressOf()));
    abi::WindowId windowId{};
    if (SUCCEEDED(hr))
        hr = environment->get_AppWindowId(&windowId);
    using WindowFromId = HRESULT(WINAPI*)(abi::WindowId, HWND*);
    auto module = GetModuleHandleW(L"Microsoft.Internal.FrameworkUdk.dll");
    auto getWindow =
        module ? std::bit_cast<WindowFromId>(GetProcAddress(module, "Windowing_GetWindowFromWindowId"))
               : nullptr;
    if (FAILED(hr) || !getWindow)
        return FAILED(hr) ? hr : E_NOINTERFACE;
    hr = getWindow(windowId, &host);
    ComPtr<abi::IGeneralTransform> general;
    if (SUCCEEDED(hr))
        hr = ui->TransformToVisual(nullptr, reinterpret_cast<void**>(general.GetAddressOf()));
    abi::Point point{};
    if (SUCCEEDED(hr))
        hr = general->TransformPoint({}, &point);
    abi::PointInt32 screen{};
    if (SUCCEEDED(hr))
        hr = converter->ConvertLocalToScreenWithPoint(point, &screen);
    POINT client{};
    if (FAILED(hr) || !host || !ClientToScreen(host, &client))
        return FAILED(hr) ? hr : E_FAIL;
    double scale = GetDpiForWindow(host) / 96.0;
    struct PopupMatch {
        RECT bounds;
        HWND window = nullptr;
        LONG area = 0;
    } match{{screen.x, screen.y, screen.x + static_cast<LONG>(width * scale),
             screen.y + static_cast<LONG>(height * scale)}};
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND window, LPARAM data) -> BOOL {
            auto& match = *reinterpret_cast<PopupMatch*>(data);
            wchar_t name[96]{};
            GetClassNameW(window, name, std::size(name));
            if (wcscmp(name, L"Microsoft.UI.Content.PopupWindowSiteBridge") || !IsWindowVisible(window))
                return TRUE;
            RECT rect{}, overlap{};
            GetWindowRect(window, &rect);
            if (IntersectRect(&overlap, &rect, &match.bounds)) {
                LONG area = (overlap.right - overlap.left) * (overlap.bottom - overlap.top);
                if (area > match.area) {
                    match.area = area;
                    match.window = window;
                }
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&match));
    if (!match.window)
        return S_FALSE;
    host = match.window;
    client = {};
    if (!ClientToScreen(host, &client))
        return E_FAIL;
    scale = GetDpiForWindow(host) / 96.0;
    bounds = {static_cast<float>((screen.x - client.x) / scale),
              static_cast<float>((screen.y - client.y) / scale), static_cast<float>(width),
              static_cast<float>(height)};
    return S_OK;
}
}
