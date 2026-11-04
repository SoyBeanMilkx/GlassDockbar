#pragma once
#include <cstdint>
#include <inspectable.h>
namespace glass::winui::abi {
// COM ABI declarations require external linkage with GCC optimizations.
struct Point {
    float x, y;
};
struct Size {
    float width, height;
};
struct Rect {
    float x, y, width, height;
};
struct Vector2 {
    float x, y;
};
struct Vector3 {
    float x, y, z;
};
struct Quaternion {
    float x, y, z, w;
};
struct Matrix4 {
    float value[16];
};
struct Thickness {
    double left, top, right, bottom;
};
struct CornerRadius {
    double topLeft, topRight, bottomRight, bottomLeft;
};
struct Color {
    BYTE a, r, g, b;
};
struct WindowId {
    std::uint64_t value;
};
struct PointInt32 {
    int x, y;
};
inline constexpr IID IBorderId{0x1ca13b47, 0xff5c, 0x5abc, {0xa4, 0x11, 0xa1, 0x77, 0xdf, 0x94, 0x82, 0xa9}};
struct IBorder : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_BorderBrush(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BorderBrush(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderThickness(Thickness*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BorderThickness(Thickness) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Background(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Background(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BackgroundSizing(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BackgroundSizing(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CornerRadius(CornerRadius*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CornerRadius(CornerRadius) = 0;
};
inline constexpr IID IPanelId{0x27a1b418, 0x56f3, 0x525e, {0xb8, 0x83, 0xce, 0xfe, 0xd9, 0x05, 0xee, 0xd3}};
struct IPanel : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Children(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Background(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Background(void*) = 0;
};
inline constexpr IID IGridId{0xc4496219, 0x9014, 0x58a1, {0xb4, 0xad, 0xc5, 0x04, 0x49, 0x13, 0xa5, 0xbb}};
struct IGrid : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_RowDefinitions(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ColumnDefinitions(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BackgroundSizing(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BackgroundSizing(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderBrush(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BorderBrush(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderThickness(Thickness*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BorderThickness(Thickness) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CornerRadius(CornerRadius*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CornerRadius(CornerRadius) = 0;
};
inline constexpr IID IBrushId{0x2de3cb83, 0x1329, 0x5679, {0x88, 0xf8, 0xc8, 0x22, 0xbc, 0x54, 0x42, 0xcb}};
inline constexpr IID IXamlCompositionBrushBaseFactoryId{
    0xb1626d56, 0x0f6f, 0x5416, {0xad, 0xa4, 0x5c, 0x81, 0x05, 0xd3, 0xf0, 0x82}};
struct IXamlCompositionBrushBaseFactory : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateInstance(void*, void**, void**) = 0;
};
inline constexpr IID IXamlCompositionBrushBaseProtectedId{
    0x6617e1a5, 0xe27a, 0x5b95, {0xb0, 0x3e, 0x67, 0x58, 0xb5, 0x8f, 0x92, 0xa0}};
struct IXamlCompositionBrushBaseProtected : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_CompositionBrush(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CompositionBrush(void*) = 0;
};
inline constexpr IID IFrameworkElementId{
    0xFE08F13D, 0xDC6A, 0x5495, {0xAD, 0x44, 0xC2, 0xD8, 0xD2, 0x18, 0x63, 0xB0}};
struct IFrameworkElement : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Triggers(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Resources(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Resources(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Tag(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Tag(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Language(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Language(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ActualWidth(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ActualHeight(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Width(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Width(double) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Height(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Height(double) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MinWidth(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MinWidth(double) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MaxWidth(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MaxWidth(double) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MinHeight(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MinHeight(double) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MaxHeight(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MaxHeight(double) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_HorizontalAlignment(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_HorizontalAlignment(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_VerticalAlignment(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_VerticalAlignment(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Margin(Thickness*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Margin(Thickness) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Name(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Name(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BaseUri(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_DataContext(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_DataContext(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AllowFocusOnInteraction(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AllowFocusOnInteraction(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FocusVisualMargin(Thickness*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FocusVisualMargin(Thickness) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FocusVisualSecondaryThickness(Thickness*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FocusVisualSecondaryThickness(Thickness) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FocusVisualPrimaryThickness(Thickness*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FocusVisualPrimaryThickness(Thickness) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FocusVisualSecondaryBrush(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FocusVisualSecondaryBrush(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FocusVisualPrimaryBrush(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FocusVisualPrimaryBrush(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AllowFocusWhenDisabled(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AllowFocusWhenDisabled(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Style(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Style(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Parent(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FlowDirection(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FlowDirection(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RequestedTheme(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RequestedTheme(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsLoaded(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ActualTheme(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Loaded(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Loaded(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Unloaded(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Unloaded(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_DataContextChanged(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_DataContextChanged(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_SizeChanged(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_SizeChanged(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_LayoutUpdated(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_LayoutUpdated(INT64) = 0;
};

inline constexpr IID IUIElementId{
    0xC3C01020, 0x320C, 0x5CF6, {0x9D, 0x24, 0xD3, 0x96, 0xBB, 0xFA, 0x4D, 0x8B}};
struct IUIElement : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_DesiredSize(Size*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AllowDrop(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AllowDrop(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Opacity(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Opacity(double) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Clip(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Clip(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RenderTransform(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RenderTransform(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Projection(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Projection(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Transform3D(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Transform3D(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RenderTransformOrigin(Point*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RenderTransformOrigin(Point) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsHitTestVisible(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsHitTestVisible(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Visibility(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Visibility(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RenderSize(Size*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_UseLayoutRounding(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_UseLayoutRounding(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Transitions(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Transitions(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CacheMode(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CacheMode(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsTapEnabled(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsTapEnabled(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsDoubleTapEnabled(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsDoubleTapEnabled(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CanDrag(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CanDrag(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsRightTapEnabled(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsRightTapEnabled(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsHoldingEnabled(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsHoldingEnabled(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ManipulationMode(std::uint32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ManipulationMode(std::uint32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_PointerCaptures(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ContextFlyout(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ContextFlyout(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CompositeMode(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CompositeMode(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Lights(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CanBeScrollAnchor(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CanBeScrollAnchor(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ExitDisplayModeOnAccessKeyInvoked(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ExitDisplayModeOnAccessKeyInvoked(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsAccessKeyScope(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsAccessKeyScope(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AccessKeyScopeOwner(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AccessKeyScopeOwner(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AccessKey(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AccessKey(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_KeyTipPlacementMode(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_KeyTipPlacementMode(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_KeyTipHorizontalOffset(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_KeyTipHorizontalOffset(double) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_KeyTipVerticalOffset(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_KeyTipVerticalOffset(double) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_KeyTipTarget(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_KeyTipTarget(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_XYFocusKeyboardNavigation(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_XYFocusKeyboardNavigation(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_XYFocusUpNavigationStrategy(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_XYFocusUpNavigationStrategy(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_XYFocusDownNavigationStrategy(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_XYFocusDownNavigationStrategy(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_XYFocusLeftNavigationStrategy(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_XYFocusLeftNavigationStrategy(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_XYFocusRightNavigationStrategy(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_XYFocusRightNavigationStrategy(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_KeyboardAccelerators(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_KeyboardAcceleratorPlacementTarget(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_KeyboardAcceleratorPlacementTarget(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_KeyboardAcceleratorPlacementMode(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_KeyboardAcceleratorPlacementMode(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_HighContrastAdjustment(std::uint32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_HighContrastAdjustment(std::uint32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_TabFocusNavigation(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_TabFocusNavigation(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_OpacityTransition(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_OpacityTransition(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Translation(Vector3*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Translation(Vector3) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_TranslationTransition(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_TranslationTransition(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Rotation(float*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Rotation(float) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RotationTransition(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RotationTransition(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Scale(Vector3*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Scale(Vector3) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ScaleTransition(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ScaleTransition(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_TransformMatrix(Matrix4*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_TransformMatrix(Matrix4) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CenterPoint(Vector3*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CenterPoint(Vector3) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RotationAxis(Vector3*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RotationAxis(Vector3) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ActualOffset(Vector3*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ActualSize(Vector2*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_XamlRoot(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_XamlRoot(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Shadow(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Shadow(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RasterizationScale(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RasterizationScale(double) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FocusState(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_UseSystemFocusVisuals(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_UseSystemFocusVisuals(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_XYFocusLeft(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_XYFocusLeft(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_XYFocusRight(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_XYFocusRight(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_XYFocusUp(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_XYFocusUp(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_XYFocusDown(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_XYFocusDown(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsTabStop(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsTabStop(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_TabIndex(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_TabIndex(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_KeyUp(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_KeyUp(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_KeyDown(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_KeyDown(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_GotFocus(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_GotFocus(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_LostFocus(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_LostFocus(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_DragStarting(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_DragStarting(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_DropCompleted(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_DropCompleted(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_CharacterReceived(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_CharacterReceived(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_DragEnter(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_DragEnter(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_DragLeave(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_DragLeave(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_DragOver(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_DragOver(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Drop(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Drop(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerPressed(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerPressed(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerMoved(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerMoved(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerReleased(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerReleased(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerEntered(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerEntered(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerExited(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerExited(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerCaptureLost(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerCaptureLost(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerCanceled(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerCanceled(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PointerWheelChanged(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PointerWheelChanged(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Tapped(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Tapped(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_DoubleTapped(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_DoubleTapped(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Holding(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Holding(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ContextRequested(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ContextRequested(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ContextCanceled(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ContextCanceled(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_RightTapped(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_RightTapped(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ManipulationStarting(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ManipulationStarting(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ManipulationInertiaStarting(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ManipulationInertiaStarting(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ManipulationStarted(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ManipulationStarted(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ManipulationDelta(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ManipulationDelta(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ManipulationCompleted(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ManipulationCompleted(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_AccessKeyDisplayRequested(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_AccessKeyDisplayRequested(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_AccessKeyDisplayDismissed(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_AccessKeyDisplayDismissed(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_AccessKeyInvoked(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_AccessKeyInvoked(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ProcessKeyboardAccelerators(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ProcessKeyboardAccelerators(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_GettingFocus(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_GettingFocus(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_LosingFocus(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_LosingFocus(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_NoFocusCandidateFound(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_NoFocusCandidateFound(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PreviewKeyDown(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PreviewKeyDown(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PreviewKeyUp(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PreviewKeyUp(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_BringIntoViewRequested(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_BringIntoViewRequested(INT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE Measure(Size) = 0;
    virtual HRESULT STDMETHODCALLTYPE Arrange(Rect) = 0;
    virtual HRESULT STDMETHODCALLTYPE CapturePointer(void*, bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReleasePointerCapture(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReleasePointerCaptures() = 0;
    virtual HRESULT STDMETHODCALLTYPE AddHandler(void*, void*, bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveHandler(void*, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE TransformToVisual(void*, void**) = 0;
};

inline constexpr IID IXamlRootId{
    0x60CB215A, 0xAD15, 0x520A, {0x8B, 0x01, 0x44, 0x16, 0x82, 0x4F, 0x04, 0x41}};
struct IXamlRoot : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Content(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(Size*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RasterizationScale(double*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsHostVisible(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Changed(void*, INT64*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Changed(INT64) = 0;
};

inline constexpr IID IXamlRoot2Id{
    0xBDEE0F42, 0x71CB, 0x50C5, {0x82, 0x9B, 0x46, 0x14, 0xD9, 0x8C, 0x57, 0x94}};
struct IXamlRoot2 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_ContentIslandEnvironment(void**) = 0;
};

inline constexpr IID IXamlRoot3Id{
    0xB71DBF3B, 0x2E0F, 0x5DE0, {0xAC, 0x68, 0xF0, 0xC1, 0xF6, 0x51, 0x14, 0xC8}};
struct IXamlRoot3 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_CoordinateConverter(void**) = 0;
};

inline constexpr IID IGeneralTransformId{
    0x04EEDEEB, 0x31E5, 0x54C0, {0xAE, 0x3F, 0x8B, 0xD0, 0x66, 0x45, 0xD3, 0x39}};
struct IGeneralTransform : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Inverse(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TransformPoint(Point, Point*) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryTransform(Point, Point*, bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE TransformBounds(Rect, Rect*) = 0;
};

inline constexpr IID IContentIslandEnvironmentId{
    0xC334236D, 0xDA88, 0x566D, {0x81, 0x1D, 0x74, 0xAE, 0xF2, 0xEB, 0xA9, 0x78}};
struct IContentIslandEnvironment : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_AppWindowId(WindowId*) = 0;
};

inline constexpr IID IContentCoordinateConverterId{
    0x10A11230, 0x5EB4, 0x5840, {0xA3, 0x46, 0x57, 0x0F, 0x4A, 0x49, 0x04, 0x0F}};
struct IContentCoordinateConverter : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE ConvertLocalToScreenWithPoint(Point, PointInt32*) = 0;
};

inline constexpr IID IElementCompositionPreviewStaticsId{
    0x84DA5A6C, 0x0CFA, 0x532B, {0x9B, 0x15, 0xCC, 0xD9, 0x86, 0x37, 0x43, 0x42}};
struct IElementCompositionPreviewStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetElementVisual(void*, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetElementChildVisual(void*, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetElementChildVisual(void*, void*) = 0;
};

inline constexpr IID ICompositionObjectId{
    0x0E583D49, 0xFB5E, 0x5481, {0xA4, 0x26, 0xD3, 0xC4, 0x1E, 0x05, 0x9A, 0x5A}};
struct ICompositionObject : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Compositor(void**) = 0;
};

inline constexpr IID ICompositorId{
    0x95213C13, 0xC4CB, 0x57DE, {0xB2, 0x67, 0xD2, 0x1A, 0xB9, 0x01, 0xAE, 0x38}};
struct ICompositor : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateColorKeyFrameAnimation(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateColorBrush(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateColorBrushWithColor(Color, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateContainerVisual(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateCubicBezierEasingFunction(Vector2, Vector2, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateEffectFactory(void*, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateEffectFactoryWithProperties(void*, void*, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateExpressionAnimation(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateExpressionAnimationWithExpression(void*, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateInsetClip(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateInsetClipWithInsets(float, float, float, float, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateLinearEasingFunction(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreatePropertySet(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateQuaternionKeyFrameAnimation(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateScalarKeyFrameAnimation(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateScopedBatch(std::uint32_t, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSpriteVisual(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSurfaceBrush(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSurfaceBrushWithSurface(void*, void**) = 0;
};

inline constexpr IID ICompositionSurfaceBrushId{
    0x616BB5A5, 0x0A33, 0x512D, {0xB4, 0xB1, 0x3D, 0x37, 0x34, 0xF0, 0x4A, 0xCA}};
struct ICompositionSurfaceBrush : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_BitmapInterpolationMode(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BitmapInterpolationMode(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_HorizontalAlignmentRatio(float*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_HorizontalAlignmentRatio(float) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Stretch(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Stretch(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Surface(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Surface(void*) = 0;
};

inline constexpr IID ISpriteVisualId{
    0x7E964632, 0x45E4, 0x5761, {0x80, 0x6D, 0x5B, 0x40, 0x22, 0xC1, 0x4F, 0x26}};
struct ISpriteVisual : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Brush(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Brush(void*) = 0;
};

inline constexpr IID IVisualId{0xC0EEAB6C, 0xC897, 0x5AC6, {0xA1, 0xC9, 0x63, 0xAB, 0xD5, 0x05, 0x5B, 0x9B}};
struct IVisual : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_AnchorPoint(Vector2*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AnchorPoint(Vector2) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BackfaceVisibility(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BackfaceVisibility(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderMode(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BorderMode(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CenterPoint(Vector3*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CenterPoint(Vector3) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Clip(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Clip(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CompositeMode(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CompositeMode(std::int32_t) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsVisible(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsVisible(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Offset(Vector3*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Offset(Vector3) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Opacity(float*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Opacity(float) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Orientation(Quaternion*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Orientation(Quaternion) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Parent(void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RotationAngle(float*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RotationAngle(float) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RotationAngleInDegrees(float*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RotationAngleInDegrees(float) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RotationAxis(Vector3*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RotationAxis(Vector3) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Scale(Vector3*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Scale(Vector3) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(Vector2*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Size(Vector2) = 0;
};

inline constexpr IID IVisual3Id{0x972B70B0, 0x950D, 0x5656, {0xA3, 0x80, 0xBD, 0x4A, 0x70, 0x77, 0x58, 0x68}};
struct IVisual3 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_IsHitTestVisible(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsHitTestVisible(bool) = 0;
};
}
