#pragma once

#include "XamlValue.h"

namespace glass::xaml {

inline constexpr IID UIElementId = {
    0x676d0be9, 0xb65c, 0x41c6, {0xba, 0x40, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xc1}};
struct Point {
    float x, y;
};
struct Size {
    float width, height;
};
struct Rect {
    float x, y, width, height;
};
inline constexpr IID LayoutInformationId = {
    0xcf06cf99, 0x58e9, 0x4682, {0x83, 0x26, 0x50, 0xca, 0xab, 0x65, 0xed, 0x7c}};
struct ILayoutInformationStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetLayoutExceptionElement(IInspectable*, IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetLayoutSlot(IFrameworkElement*, Rect*) = 0;
};
inline constexpr IID UIElement10Id = {
    0xd531c629, 0xad2c, 0x5f6b, {0xad, 0xcf, 0xfb, 0x87, 0x28, 0x7d, 0x18, 0xd7}};
struct Vector3 {
    float x, y, z;
};
struct IUIElement10 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_ActualOffset(Vector3* value) = 0;
};
struct IGeneralTransform : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Inverse(IGeneralTransform** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE TransformPoint(Point point, Point* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryTransform(Point point, Point* value, BYTE* result) = 0;
    virtual HRESULT STDMETHODCALLTYPE TransformBounds(Rect bounds, Rect* value) = 0;
};
struct IUIElement : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_DesiredSize(Size* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AllowDrop(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AllowDrop(BYTE value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Opacity(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Opacity(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Clip(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Clip(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RenderTransform(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RenderTransform(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Projection(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Projection(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RenderTransformOrigin(Point* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RenderTransformOrigin(Point value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsHitTestVisible(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsHitTestVisible(BYTE value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Visibility(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Visibility(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RenderSize(Size* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_UseLayoutRounding(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_UseLayoutRounding(BYTE value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Transitions(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Transitions(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CacheMode(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CacheMode(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsTapEnabled(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsTapEnabled(BYTE value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsDoubleTapEnabled(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsDoubleTapEnabled(BYTE value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsRightTapEnabled(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsRightTapEnabled(BYTE value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsHoldingEnabled(BYTE* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsHoldingEnabled(BYTE value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ManipulationMode(unsigned* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ManipulationMode(unsigned value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_PointerCaptures(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_KeyUp(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_KeyUp(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_KeyDown(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_KeyDown(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_GotFocus(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_GotFocus(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_LostFocus(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_LostFocus(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_DragEnter(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_DragEnter(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_DragLeave(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_DragLeave(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_DragOver(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_DragOver(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Drop(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Drop(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerPressed(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerPressed(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerMoved(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerMoved(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerReleased(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerReleased(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerEntered(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerEntered(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerExited(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerExited(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerCaptureLost(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerCaptureLost(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerCanceled(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerCanceled(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerWheelChanged(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerWheelChanged(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Tapped(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Tapped(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_DoubleTapped(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_DoubleTapped(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Holding(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Holding(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_RightTapped(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_RightTapped(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ManipulationStarting(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ManipulationStarting(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ManipulationInertiaStarting(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ManipulationInertiaStarting(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ManipulationStarted(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ManipulationStarted(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ManipulationDelta(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ManipulationDelta(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ManipulationCompleted(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ManipulationCompleted(INT64 token) = 0;
    virtual HRESULT STDMETHODCALLTYPE Measure(Size available) = 0;
    virtual HRESULT STDMETHODCALLTYPE Arrange(Rect bounds) = 0;
    virtual HRESULT STDMETHODCALLTYPE CapturePointer(IInspectable* pointer, BYTE* result) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReleasePointerCapture(IInspectable* pointer) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReleasePointerCaptures() = 0;
    virtual HRESULT STDMETHODCALLTYPE AddHandler(IInspectable* event, IInspectable* handler,
                                                 BYTE handled) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveHandler(IInspectable* event, IInspectable* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE TransformToVisual(IUIElement* target, IGeneralTransform** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE InvalidateMeasure() = 0;
    virtual HRESULT STDMETHODCALLTYPE InvalidateArrange() = 0;
    virtual HRESULT STDMETHODCALLTYPE UpdateLayout() = 0;
};

}
