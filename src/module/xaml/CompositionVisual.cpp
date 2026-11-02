#include "CompositionVisual.h"
#include "XamlGeometry.h"
#include <roapi.h>
#include <winstring.h>

namespace glass::composition {

struct Preview : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetElementVisual(xaml::IUIElement* element, IInspectable** visual) = 0;
};

struct Object2 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Comment(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Comment(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ImplicitAnimations(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ImplicitAnimations(IInspectable* value) = 0;
};

struct Pair : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Key(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Value(IInspectable** value) = 0;
};

struct Iterator : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Current(Pair** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_HasCurrent(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveNext(BYTE* value) = 0;
};

struct Iterable : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE First(Iterator** value) = 0;
};

constexpr IID Object2Id = {0xef874ea1, 0x5cff, 0x4b68, {0x9e, 0x30, 0xa1, 0x51, 0x9d, 0x08, 0xba, 0x03}};

HRESULT Collection(IInspectable* visual, ComPtr<Object2>& object, ComPtr<IInspectable>& collection) {
    HRESULT hr = visual->QueryInterface(Object2Id, reinterpret_cast<void**>(object.GetAddressOf()));
    return FAILED(hr) ? hr : object->get_ImplicitAnimations(collection.GetAddressOf());
}

template <typename Action> HRESULT Visit(IInspectable* collection, Action action) {
    if (!collection) {
        return S_OK;
    }
    constexpr IID iterableId = {0xc739c420, 0x64b2, 0x53f2, {0x89, 0xb9, 0x05, 0x90, 0x6a, 0xba, 0x7c, 0xb0}};
    ComPtr<Iterable> iterable;
    HRESULT hr = collection->QueryInterface(iterableId, reinterpret_cast<void**>(iterable.GetAddressOf()));
    ComPtr<Iterator> iterator;
    if (SUCCEEDED(hr)) {
        hr = iterable->First(iterator.GetAddressOf());
    }
    BYTE current = FALSE;
    if (SUCCEEDED(hr)) {
        hr = iterator->get_HasCurrent(&current);
    }
    while (SUCCEEDED(hr) && current) {
        ComPtr<Pair> pair;
        HSTRING key = nullptr;
        hr = iterator->get_Current(pair.GetAddressOf());
        if (SUCCEEDED(hr)) {
            hr = pair->get_Key(&key);
        }
        if (SUCCEEDED(hr)) {
            hr = action(key, pair.Get());
        }
        WindowsDeleteString(key);
        if (SUCCEEDED(hr)) {
            hr = iterator->MoveNext(&current);
        }
    }
    return hr;
}

}

namespace glass {

HRESULT VisualOf(IInspectable* object, ComPtr<IInspectable>& visual) {
    if (!object) {
        return E_POINTER;
    }
    ComPtr<xaml::IUIElement> element;
    HRESULT hr = object->QueryInterface(xaml::UIElementId, reinterpret_cast<void**>(element.GetAddressOf()));
    if (FAILED(hr)) {
        return hr;
    }
    constexpr wchar_t type[] = L"Windows.UI.Xaml.Hosting.ElementCompositionPreview";
    constexpr IID previewId = {0x08c92b38, 0xec99, 0x4c55, {0xbc, 0x85, 0xa1, 0xc1, 0x80, 0xb2, 0x76, 0x46}};
    HSTRING name = nullptr;
    hr = WindowsCreateString(type, std::size(type) - 1, &name);
    ComPtr<composition::Preview> preview;
    if (SUCCEEDED(hr)) {
        hr = RoGetActivationFactory(name, previewId, reinterpret_cast<void**>(preview.GetAddressOf()));
    }
    WindowsDeleteString(name);
    return FAILED(hr) ? hr : preview->GetElementVisual(element.Get(), visual.GetAddressOf());
}

HRESULT AnimationKeys(IInspectable* visual, std::vector<std::wstring>& keys) {
    keys.clear();
    if (!visual) {
        return E_POINTER;
    }
    ComPtr<composition::Object2> object;
    ComPtr<IInspectable> collection;
    HRESULT hr = composition::Collection(visual, object, collection);
    return FAILED(hr) ? hr : composition::Visit(collection.Get(), [&](HSTRING key, composition::Pair*) {
        keys.emplace_back(WindowsGetStringRawBuffer(key, nullptr));
        return S_OK;
    });
}

}
