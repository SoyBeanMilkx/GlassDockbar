#include "XamlValue.h"
#include <roapi.h>
#include <winstring.h>

namespace glass {

// COM ABI interfaces need external linkage to prevent GCC from devirtualizing their calls.
struct XamlReaderStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Load(HSTRING text, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE LoadWithInitialTemplateValidation(HSTRING text,
                                                                        IInspectable** result) = 0;
};

struct Setter : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Property(xaml::IDependencyProperty** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Property(xaml::IDependencyProperty* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Value(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Value(IInspectable* value) = 0;
};

struct NativePropertyValue : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Type(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsNumericScalar(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUInt8(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetInt16(INT16* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUInt16(UINT16* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetInt32(INT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUInt32(UINT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetInt64(INT64* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUInt64(UINT64* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSingle(float* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDouble(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetChar16(wchar_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetBoolean(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetString(HSTRING* value) = 0;
};

namespace {

std::wstring Attribute(std::wstring_view value) {
    std::wstring result;
    for (wchar_t character : value) {
        switch (character) {
        case L'&':
            result += L"&amp;";
            break;
        case L'\"':
            result += L"&quot;";
            break;
        case L'<':
            result += L"&lt;";
            break;
        case L'>':
            result += L"&gt;";
            break;
        default:
            result += character;
        }
    }
    return result;
}

constexpr IID ReaderId = {0x9891c6bd, 0x534f, 0x4955, {0xb8, 0x5a, 0x8a, 0x8d, 0xc0, 0xdc, 0xa6, 0x02}};
constexpr IID SetterId = {0xa73ded29, 0xb4ae, 0x4a81, {0xbe, 0x85, 0xe6, 0x90, 0xba, 0x0d, 0x3b, 0x6e}};
constexpr IID PropertyStaticsId = {
    0x49e5f28f, 0x8259, 0x4d5c, {0xaa, 0xe0, 0x83, 0xd5, 0x6d, 0xbb, 0x68, 0xd9}};

class String {
public:
    explicit String(const std::wstring& value) {
        m_result = WindowsCreateString(value.c_str(), static_cast<UINT32>(value.size()), &m_value);
    }
    ~String() {
        WindowsDeleteString(m_value);
    }
    HSTRING Get() const {
        return m_value;
    }
    HRESULT Result() const {
        return m_result;
    }
    String(const String&) = delete;
    String& operator=(const String&) = delete;

private:
    HSTRING m_value = nullptr;
    HRESULT m_result;
};

}

HRESULT ParseSetter(const std::wstring& property, const std::wstring& value, bool objectValue,
                    PropertyValue& result) {
    String className(L"Windows.UI.Xaml.Markup.XamlReader");
    if (FAILED(className.Result())) {
        return className.Result();
    }
    ComPtr<XamlReaderStatics> reader;
    HRESULT hr =
        RoGetActivationFactory(className.Get(), ReaderId, reinterpret_cast<void**>(reader.GetAddressOf()));
    if (FAILED(hr)) {
        return hr;
    }
    std::wstring markup =
        L"<Setter xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" Property=\"" + property;
    markup += objectValue ? L"\"><Setter.Value>" + value + L"</Setter.Value></Setter>"
                          : L"\" Value=\"" + Attribute(value) + L"\"/>";
    String text(markup);
    if (FAILED(text.Result())) {
        return text.Result();
    }
    ComPtr<IInspectable> object;
    hr = reader->Load(text.Get(), object.GetAddressOf());
    ComPtr<Setter> setter;
    if (SUCCEEDED(hr)) {
        hr = object->QueryInterface(SetterId, reinterpret_cast<void**>(setter.GetAddressOf()));
    }
    if (SUCCEEDED(hr)) {
        hr = setter->get_Property(result.property.GetAddressOf());
    }
    if (SUCCEEDED(hr)) {
        hr = setter->get_Value(result.value.GetAddressOf());
    }
    return hr;
}

HRESULT GetUnsetValue(ComPtr<IInspectable>& result) {
    String className(L"Windows.UI.Xaml.DependencyProperty");
    if (FAILED(className.Result())) {
        return className.Result();
    }
    ComPtr<xaml::IDependencyPropertyStatics> statics;
    HRESULT hr = RoGetActivationFactory(className.Get(), PropertyStaticsId,
                                        reinterpret_cast<void**>(statics.GetAddressOf()));
    return FAILED(hr) ? hr : statics->get_UnsetValue(result.GetAddressOf());
}

HRESULT DoubleValue(IInspectable* object, double& result) {
    constexpr IID propertyValueId = {
        0x4bd682dd, 0x7554, 0x40e9, {0x9a, 0x9b, 0x82, 0x65, 0x4e, 0xde, 0x7e, 0x62}};
    if (!object) {
        return E_POINTER;
    }
    ComPtr<NativePropertyValue> value;
    HRESULT hr = object->QueryInterface(propertyValueId, reinterpret_cast<void**>(value.GetAddressOf()));
    return FAILED(hr) ? hr : value->GetDouble(&result);
}

HRESULT StringValue(IInspectable* object, std::wstring& result) {
    result.clear();
    if (!object) {
        return S_FALSE;
    }
    constexpr IID propertyValueId = {
        0x4bd682dd, 0x7554, 0x40e9, {0x9a, 0x9b, 0x82, 0x65, 0x4e, 0xde, 0x7e, 0x62}};
    ComPtr<NativePropertyValue> value;
    HRESULT hr = object->QueryInterface(propertyValueId, reinterpret_cast<void**>(value.GetAddressOf()));
    HSTRING text = nullptr;
    if (SUCCEEDED(hr)) {
        hr = value->GetString(&text);
    }
    if (SUCCEEDED(hr)) {
        UINT32 length = 0;
        const auto* data = WindowsGetStringRawBuffer(text, &length);
        result.assign(data, length);
    }
    WindowsDeleteString(text);
    return hr;
}

}
