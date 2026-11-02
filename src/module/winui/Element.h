#pragma once
#include "Abi.h"
#include <wrl/client.h>

namespace glass::winui {
template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;
template <class T> HRESULT Query(IUnknown* source, REFIID id, ComPtr<T>& value) {
    return source ? source->QueryInterface(id, reinterpret_cast<void**>(value.ReleaseAndGetAddressOf()))
                  : E_POINTER;
}
HRESULT Factory(const wchar_t* name, REFIID id, void** value);
HRESULT Geometry(IInspectable* element, HWND& host, abi::Rect& bounds);
}
