#define ____FIReference_1_boolean_INTERFACE_DEFINED__
#include "ElementTree.h"
#include "module/xaml/CompositionVisual.h"
#include "module/xaml/XamlGeometry.h"
#include "utils/Handle.h"
#include "utils/Paths.h"
#include <sstream>
#include <windows.foundation.h>
#include <windows.ui.composition.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>
#include <winstring.h>

namespace glass {

struct TreeTransitions : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetAt(unsigned index, IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(unsigned* value) = 0;
};

struct TreeVisual : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_AnchorPoint(xaml::Point* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AnchorPoint(xaml::Point value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BackfaceVisibility(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BackfaceVisibility(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderMode(int* value) = 0;
};

namespace {

std::wstring Quote(std::wstring_view text) {
    std::wstring result = L"\"";
    for (wchar_t character : text) {
        if (character == L'"' || character == L'\\') {
            result += L'\\';
            result += character;
        } else if (character < 0x20) {
            wchar_t escaped[7]{};
            std::swprintf(escaped, std::size(escaped), L"\\u%04x", static_cast<unsigned>(character));
            result += escaped;
        } else {
            result += character;
        }
    }
    return result + L'"';
}

void WriteMotion(std::wostringstream& text, IInspectable* object) {
    ComPtr<xaml::IUIElement> ui;
    if (SUCCEEDED(object->QueryInterface(xaml::UIElementId, reinterpret_cast<void**>(ui.GetAddressOf())))) {
        double opacity = 1;
        int visibility = 0;
        BYTE hitTestVisible = FALSE;
        if (SUCCEEDED(ui->get_Opacity(&opacity))) {
            text << L",\"opacity\":" << opacity;
        }
        if (SUCCEEDED(ui->get_Visibility(&visibility))) {
            text << L",\"visible\":" << (visibility == 0 ? L"true" : L"false");
        }
        if (SUCCEEDED(ui->get_IsHitTestVisible(&hitTestVisible))) {
            text << L",\"hitTestVisible\":" << (hitTestVisible ? L"true" : L"false");
        }
        ComPtr<IInspectable> clip;
        if (SUCCEEDED(ui->get_Clip(clip.GetAddressOf()))) {
            text << L",\"clip\":";
            if (!clip) {
                text << L"null";
            } else {
                HSTRING name = nullptr;
                clip->GetRuntimeClassName(&name);
                text << L"{\"type\":" << Quote(name ? WindowsGetStringRawBuffer(name, nullptr) : L"");
                WindowsDeleteString(name);
                PropertyValue property;
                ComPtr<xaml::IDependencyObject> geometry;
                ComPtr<IInspectable> boxed;
                ComPtr<ABI::Windows::Foundation::IPropertyValue> value;
                ABI::Windows::Foundation::Rect rect{};
                if (SUCCEEDED(clip->QueryInterface(xaml::DependencyObjectId,
                                                   reinterpret_cast<void**>(geometry.GetAddressOf()))) &&
                    SUCCEEDED(ParseSetter(L"RectangleGeometry.Rect", L"0,0,0,0", false, property)) &&
                    SUCCEEDED(geometry->GetValue(property.property.Get(), boxed.GetAddressOf())) &&
                    SUCCEEDED(boxed.As(&value)) && SUCCEEDED(value->GetRect(&rect))) {
                    text << L",\"rect\":[" << rect.X << L"," << rect.Y << L"," << rect.Width << L","
                         << rect.Height << L"]";
                }
                text << L"}";
            }
        }
        ComPtr<IInspectable> transitions;
        if (SUCCEEDED(ui->get_Transitions(transitions.GetAddressOf())) && transitions) {
            unsigned count = 0;
            auto list = static_cast<TreeTransitions*>(transitions.Get());
            if (SUCCEEDED(list->get_Size(&count))) {
                text << L",\"transitions\":[";
                for (unsigned i = 0; i < count; ++i) {
                    ComPtr<IInspectable> transition;
                    HSTRING name = nullptr;
                    if (SUCCEEDED(list->GetAt(i, transition.GetAddressOf())) && transition) {
                        transition->GetRuntimeClassName(&name);
                    }
                    text << (i ? L"," : L"") << Quote(name ? WindowsGetStringRawBuffer(name, nullptr) : L"");
                    WindowsDeleteString(name);
                }
                text << L"]";
            }
        }
    }
    ComPtr<IInspectable> visual;
    VisualOf(object, visual);
    ComPtr<ABI::Windows::UI::Composition::IVisual> nativeVisual;
    if (visual && SUCCEEDED(visual.As(&nativeVisual))) {
        ABI::Windows::Foundation::Numerics::Vector3 scale{}, center{};
        if (SUCCEEDED(nativeVisual->get_Scale(&scale)) && SUCCEEDED(nativeVisual->get_CenterPoint(&center))) {
            text << L",\"visualScale\":[" << scale.X << L"," << scale.Y << L"," << scale.Z << L"]"
                 << L",\"visualCenter\":[" << center.X << L"," << center.Y << L"," << center.Z << L"]";
        }
        ComPtr<ABI::Windows::UI::Composition::ICompositionClip> clip;
        ComPtr<ABI::Windows::UI::Composition::IInsetClip> inset;
        if (SUCCEEDED(nativeVisual->get_Clip(clip.GetAddressOf())) && clip && SUCCEEDED(clip.As(&inset))) {
            float left = 0, top = 0, right = 0, bottom = 0;
            inset->get_LeftInset(&left);
            inset->get_TopInset(&top);
            inset->get_RightInset(&right);
            inset->get_BottomInset(&bottom);
            text << L",\"visualClip\":[" << left << L"," << top << L"," << right << L"," << bottom << L"]";
        }
    }
    constexpr IID visualId = {0x117e202d, 0xa859, 0x4c89, {0x87, 0x3b, 0xc2, 0xaa, 0x56, 0x67, 0x88, 0xe3}};
    ComPtr<TreeVisual> properties;
    auto target = visual ? visual.Get() : object;
    int borderMode = 0;
    if (SUCCEEDED(target->QueryInterface(visualId, reinterpret_cast<void**>(properties.GetAddressOf()))) &&
        SUCCEEDED(properties->get_BorderMode(&borderMode))) {
        text << L",\"borderMode\":" << borderMode;
    }
    std::vector<std::wstring> keys;
    if (SUCCEEDED(AnimationKeys(target, keys))) {
        text << L",\"implicitAnimations\":[";
        for (size_t i = 0; i < keys.size(); ++i) {
            text << (i ? L"," : L"") << Quote(keys[i]);
        }
        text << L"]";
    }
}

} // namespace

std::wstring ElementTreePath(DWORD processId, DWORD threadId) {
    return LogDirectory() + L"\\tree-" + std::to_wstring(processId) + L"-" + std::to_wstring(threadId) +
           L".json";
}

HRESULT SaveElementTree(const ElementRegistry& elements) {
    auto entries = elements.Find({L"", L"", 0, false});
    if (entries.empty()) {
        return S_OK;
    }
    std::wostringstream text;
    text.imbue(std::locale::classic());
    text << L"[\n";
    bool first = true;
    for (const auto& element : entries) {
        ElementInfo info;
        if (FAILED(element.Describe(info))) {
            continue;
        }
        ElementSize size;
        HRESULT measured = element.Size(size);
        ComPtr<IInspectable> object;
        HRESULT resolved =
            element.Resolve(__uuidof(IInspectable), reinterpret_cast<void**>(object.GetAddressOf()));
        text << (first ? L"" : L",\n") << L"  {\"id\":" << info.id << L",\"parent\":" << info.parent
             << L",\"threadId\":" << info.threadId << L",\"type\":" << Quote(info.type) << L",\"name\":"
             << Quote(info.name) << L",\"accessible\":" << (SUCCEEDED(resolved) ? L"true" : L"false");
        if (SUCCEEDED(measured)) {
            text << L",\"width\":" << size.width << L",\"height\":" << size.height;
        }
        ElementBounds bounds;
        if (SUCCEEDED(element.Bounds(bounds))) {
            text << L",\"x\":" << bounds.x << L",\"y\":" << bounds.y << L",\"bounds\":[" << bounds.x << L","
                 << bounds.y << L"," << bounds.width << L"," << bounds.height << L"]";
        }
        bool loaded = false;
        if (SUCCEEDED(elements.LayoutBounds(element, bounds))) {
            text << L",\"layoutBounds\":[" << bounds.x << L"," << bounds.y << L"," << bounds.width << L","
                 << bounds.height << L"]";
        }
        if (SUCCEEDED(element.Loaded(loaded))) {
            text << L",\"loaded\":" << (loaded ? L"true" : L"false");
        }
        if (SUCCEEDED(resolved) && object) {
            WriteMotion(text, object.Get());
            ComPtr<IDesktopWindowXamlSourceNative> source;
            HWND island = nullptr;
            if (SUCCEEDED(object.As(&source)) && SUCCEEDED(source->get_WindowHandle(&island))) {
                HWND host = GetAncestor(island, GA_ROOT);
                RECT rect{};
                wchar_t type[64]{};
                GetWindowRect(host, &rect);
                GetClassNameW(host, type, std::size(type));
                text << L",\"island\":" << reinterpret_cast<UINT_PTR>(island) << L",\"window\":"
                     << reinterpret_cast<UINT_PTR>(host) << L",\"windowClass\":" << Quote(type)
                     << L",\"windowVisible\":" << (IsWindowVisible(host) ? L"true" : L"false")
                     << L",\"windowRect\":[" << rect.left << L"," << rect.top << L"," << rect.right << L","
                     << rect.bottom << L"]";
                RECT client{}, region{};
                GetClientRect(host, &client);
                POINT origin{};
                ClientToScreen(host, &origin);
                OffsetRect(&client, origin.x, origin.y);
                int regionKind = GetWindowRgnBox(host, &region);
                text << L",\"windowClientRect\":[" << client.left << L"," << client.top << L","
                     << client.right << L"," << client.bottom << L"],\"windowRegionKind\":" << regionKind;
                if (regionKind != ERROR)
                    text << L",\"windowRegion\":[" << region.left << L"," << region.top << L","
                         << region.right << L"," << region.bottom << L"]";
            }
        }
        text << L"}";
        first = false;
    }
    text << L"\n]\n";
    auto path = ElementTreePath(GetCurrentProcessId(), GetCurrentThreadId());
    if (path.empty()) {
        return HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND);
    }
    auto directory = path.substr(0, path.find_last_of(L'\\'));
    CreateDirectoryW(directory.c_str(), nullptr);
    auto wide = text.str();
    int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0,
                                   nullptr, nullptr);
    if (!size) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    std::string utf8(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), size, nullptr,
                        nullptr);
    Handle file(CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    DWORD written = 0;
    if (!WriteFile(file.Get(), utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr)) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    return written == utf8.size() ? S_OK : HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
}

} // namespace glass
