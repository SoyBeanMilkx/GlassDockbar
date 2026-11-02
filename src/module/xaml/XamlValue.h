#pragma once

#include <inspectable.h>
#include <string>
#include <wrl/client.h>

namespace glass {

// Only the required ABI prefixes are declared to avoid MinGW's conflicting WinRT generic definitions.
namespace xaml {
inline constexpr IID DependencyObjectId = {
    0x5c526665, 0xf60e, 0x4912, {0xaf, 0x59, 0x5f, 0xe0, 0x68, 0x0f, 0x08, 0x9d}};
inline constexpr IID FrameworkElementId = {
    0xa391d09b, 0x4a99, 0x4b7c, {0x9d, 0x8d, 0x6f, 0xa5, 0xd0, 0x1f, 0x6f, 0xbf}};
inline constexpr IID FrameworkElement7Id = {
    0x2263886c, 0xc069, 0x570f, {0xb9, 0xcc, 0x9e, 0x21, 0xdd, 0x02, 0x8d, 0x8e}};
inline constexpr IID BindingExpressionId = {
    0x516a19a5, 0xc2fd, 0x4a9e, {0x9f, 0xd3, 0x9a, 0xa4, 0x2f, 0x99, 0x5a, 0x3c}};
inline constexpr IID BindingBaseId = {
    0x1589a2ab, 0x3d15, 0x49bc, {0xa4, 0x47, 0x8a, 0x54, 0x48, 0xe5, 0x88, 0x70}};
struct IBindingExpression : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_DataItem(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ParentBinding(IInspectable** value) = 0;
};
struct IDependencyProperty : IInspectable {};
struct IDependencyObject : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetValue(IDependencyProperty* property, IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetValue(IDependencyProperty* property, IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE ClearValue(IDependencyProperty* property) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReadLocalValue(IDependencyProperty* property, IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAnimationBaseValue(IDependencyProperty* property,
                                                            IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Dispatcher(IInspectable** value) = 0;
};
struct IDependencyPropertyStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_UnsetValue(IInspectable** value) = 0;
};
struct Thickness {
    double left, top, right, bottom;
};
struct IFrameworkElement : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Triggers(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Resources(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Resources(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Tag(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Tag(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Language(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Language(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ActualWidth(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ActualHeight(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Width(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Width(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Height(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Height(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MinWidth(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MinWidth(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MaxWidth(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MaxWidth(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MinHeight(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MinHeight(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MaxHeight(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MaxHeight(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_HorizontalAlignment(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_HorizontalAlignment(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_VerticalAlignment(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_VerticalAlignment(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Margin(Thickness* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Margin(Thickness value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Name(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Name(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BaseUri(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_DataContext(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_DataContext(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Style(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Style(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Parent(IDependencyObject** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FlowDirection(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FlowDirection(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Loaded(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Loaded(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Unloaded(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Unloaded(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_SizeChanged(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_SizeChanged(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_LayoutUpdated(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_LayoutUpdated(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE FindName(HSTRING name, IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetBinding(IDependencyProperty* property, IInspectable* binding) = 0;
};
struct IFrameworkElement7 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_IsLoaded(BYTE* value) = 0;
};
}
template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;

struct PropertyValue {
    ComPtr<xaml::IDependencyProperty> property;
    ComPtr<IInspectable> value;
};

HRESULT ParseSetter(const std::wstring& property, const std::wstring& value, bool objectValue,
                    PropertyValue& result);
HRESULT GetUnsetValue(ComPtr<IInspectable>& result);
HRESULT StringValue(IInspectable* object, std::wstring& result);
HRESULT DoubleValue(IInspectable* object, double& result);

}
