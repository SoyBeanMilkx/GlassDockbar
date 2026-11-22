#include "GridLayout.h"
#include "diag/Log.h"

namespace glass {

struct DefinitionVector : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetAt(unsigned index, IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(unsigned* size) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetView(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE IndexOf(IInspectable* value, unsigned* index, BYTE* found) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAt(unsigned index, IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE InsertAt(unsigned index, IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveAt(unsigned index) = 0;
    virtual HRESULT STDMETHODCALLTYPE Append(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveAtEnd() = 0;
    virtual HRESULT STDMETHODCALLTYPE Clear() = 0;
};

struct NativeGrid : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_RowDefinitions(DefinitionVector** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ColumnDefinitions(DefinitionVector** value) = 0;
};

constexpr IID GridId = {0xfd104460, 0x2e15, 0x4ba3, {0x8b, 0x8f, 0xfa, 0x69, 0x3a, 0x41, 0x61, 0xe9}};

HRESULT GridLayout::Supports(const Element& element, bool& supported) {
    supported = false;
    ComPtr<IInspectable> object;
    HRESULT hr = element.Resolve(IID_PPV_ARGS(object.GetAddressOf()));
    if (FAILED(hr))
        return hr;
    ComPtr<NativeGrid> grid;
    hr = object->QueryInterface(GridId, reinterpret_cast<void**>(grid.GetAddressOf()));
    supported = SUCCEEDED(hr);
    return hr == E_NOINTERFACE ? S_OK : hr;
}

GridLayout::~GridLayout() {
    HRESULT hr = Restore();
    if (FAILED(hr)) {
        Log(L"Cannot restore grid definitions", hr);
    }
}

HRESULT GridLayout::Replace(DefinitionList& list, IInspectable* collection, bool columns,
                            const std::vector<std::wstring>& lengths) {
    auto* target = static_cast<DefinitionVector*>(collection);
    unsigned size = 0;
    HRESULT hr = target->get_Size(&size);
    if (FAILED(hr)) {
        return hr;
    }
    std::vector<ComPtr<IInspectable>> original;
    for (unsigned i = 0; i < size; ++i) {
        ComPtr<IInspectable> definition;
        hr = target->GetAt(i, definition.GetAddressOf());
        if (FAILED(hr)) {
            return hr;
        }
        original.push_back(std::move(definition));
    }
    constexpr IID columnId = {0xf7f1b229, 0xf024, 0x467f, {0x97, 0x0a, 0x7e, 0x70, 0x56, 0x15, 0xdb, 0x7b}};
    constexpr IID rowId = {0x4abae829, 0xd80c, 0x4a5e, {0xa4, 0x8c, 0xf8, 0xb3, 0xd3, 0xb6, 0x53, 0x3d}};
    std::vector<ComPtr<IInspectable>> replacements;
    for (const auto& length : lengths) {
        auto markup = columns ? L"<ColumnDefinition Width=\"" + length + L"\"/>"
                              : L"<RowDefinition Height=\"" + length + L"\"/>";
        PropertyValue parsed;
        hr = ParseSetter(L"FrameworkElement.Tag", markup, true, parsed);
        ComPtr<IInspectable> definition;
        if (SUCCEEDED(hr)) {
            hr = parsed.value->QueryInterface(columns ? columnId : rowId,
                                              reinterpret_cast<void**>(definition.GetAddressOf()));
        }
        if (FAILED(hr)) {
            return hr;
        }
        replacements.push_back(std::move(definition));
    }
    list.original = std::move(original);
    list.collection = collection;
    hr = target->Clear();
    for (const auto& definition : replacements) {
        if (FAILED(hr)) {
            break;
        }
        hr = target->Append(definition.Get());
    }
    return hr;
}

HRESULT GridLayout::Apply(const Element& grid, const std::vector<std::wstring>& columns,
                          const std::vector<std::wstring>& rows) {
    if (m_columns.collection || m_rows.collection) {
        return S_OK;
    }
    ComPtr<NativeGrid> object;
    HRESULT hr = grid.Resolve(GridId, reinterpret_cast<void**>(object.GetAddressOf()));
    ComPtr<DefinitionVector> collection;
    if (SUCCEEDED(hr) && !columns.empty()) {
        hr = object->get_ColumnDefinitions(collection.GetAddressOf());
        if (SUCCEEDED(hr)) {
            hr = Replace(m_columns, collection.Get(), true, columns);
        }
    }
    collection.Reset();
    if (SUCCEEDED(hr) && !rows.empty()) {
        hr = object->get_RowDefinitions(collection.GetAddressOf());
        if (SUCCEEDED(hr)) {
            hr = Replace(m_rows, collection.Get(), false, rows);
        }
    }
    if (FAILED(hr)) {
        Restore();
    }
    return hr;
}

HRESULT GridLayout::Restore() {
    HRESULT result = S_OK;
    for (auto* list : {&m_columns, &m_rows}) {
        if (!list->collection) {
            continue;
        }
        auto* collection = static_cast<DefinitionVector*>(list->collection.Get());
        HRESULT hr = collection->Clear();
        for (const auto& definition : list->original) {
            if (FAILED(hr)) {
                break;
            }
            hr = collection->Append(definition.Get());
        }
        if (FAILED(hr) && hr != ElementExpired) {
            result = hr;
        } else {
            list->original.clear();
            list->collection.Reset();
        }
    }
    return result;
}

}
