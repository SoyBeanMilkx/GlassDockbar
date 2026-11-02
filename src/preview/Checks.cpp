#define ____FIReference_1_boolean_INTERFACE_DEFINED__
#include "BackdropPixelShader.h"
#include "BackdropVertexShader.h"
#include "material/d3d11/Texture.h"
#include "module/taskbar/TaskbarInstance.h"
#include "module/xaml/Automation.h"
#include "module/xaml/CompositionVisual.h"
#include "module/xaml/PositionObserver.h"
#include "module/xaml/UiDispatcher.h"
#include "module/xaml/XamlGeometry.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <roapi.h>
#include <stdexcept>
#include <thread>
#include <windows.foundation.h>
#include <windows.ui.composition.h>
#include <windows.ui.h>
#include <winstring.h>

using namespace glass;

void CheckGlassAppearance();

struct XamlManagerStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE InitializeForCurrentThread(IInspectable** manager) = 0;
};

namespace {

void Require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void Check(HRESULT result, const char* message) {
    if (FAILED(result)) {
        std::fprintf(stderr, "%s: 0x%08lx\n", message, static_cast<unsigned long>(result));
        throw std::runtime_error(message);
    }
}

ComPtr<IInspectable> InitializeXaml() {
    constexpr wchar_t type[] = L"Windows.UI.Xaml.Hosting.WindowsXamlManager";
    constexpr IID managerId = {0x28258a12, 0x7d82, 0x505b, {0xb2, 0x10, 0x71, 0x2b, 0x04, 0xa5, 0x88, 0x82}};
    HSTRING name = nullptr;
    Check(WindowsCreateString(type, std::size(type) - 1, &name), "Create XAML class name");
    ComPtr<XamlManagerStatics> factory;
    HRESULT hr = RoGetActivationFactory(name, managerId, reinterpret_cast<void**>(factory.GetAddressOf()));
    WindowsDeleteString(name);
    Check(hr, "Find XAML manager");
    ComPtr<IInspectable> manager;
    Check(factory->InitializeForCurrentThread(manager.GetAddressOf()), "Initialize XAML manager");
    return manager;
}

ComPtr<IInspectable> Create(const wchar_t* markup = L"<Grid/>") {
    PropertyValue value;
    Check(ParseSetter(L"FrameworkElement.Tag", markup, true, value), "Create XAML object");
    return value.value;
}

Element Named(const ElementRegistry& elements, const wchar_t* name) {
    auto found = elements.Find({L"", name});
    Require(found.size() == 1, "Find unique element by name");
    return found.front();
}

int Column(const Element& element) {
    PropertyValue property;
    Check(ParseSetter(L"Grid.Column", L"0", false, property), "Resolve grid column property");
    ComPtr<IInspectable> boxed;
    Check(element.Read(property.property.Get(), boxed), "Read grid column");
    ComPtr<ABI::Windows::Foundation::IPropertyValue> value;
    Check(boxed.As(&value), "Unbox grid column");
    INT32 column = 0;
    Check(value->GetInt32(&column), "Read grid column value");
    return column;
}

void CheckRegistry() {
    ElementRegistry elements(TaskbarInstance::IsRootType);
    auto object = Create();
    elements.Add(2, 1, 0, L"Grid", L"Child", object.Get());
    Require(elements.Find().empty(), "Orphan is outside the configured roots");
    elements.Add(1, 0, 0, L"Taskbar.TaskbarFrame", L"Frame", object.Get());
    auto child = Named(elements, L"Child");
    auto frame = Named(elements, L"Frame");
    Require(elements.Children(frame.Id()).size() == 1, "Adopt child reported before parent");
    elements.Add(3, 1, 1, L"Grid", L"Other", object.Get());
    auto other = Named(elements, L"Other");
    elements.Add(2, 3, 0, L"Border", L"Renamed", object.Get());
    Require(elements.Find({L"Grid", L"Child"}).empty(), "Remove old type and name index entries");
    Require(Named(elements, L"Renamed").Id() == child.Id(), "Reparent without changing identity");
    Require(elements.Find({L"", L"", other.Id()}).size() == 2, "Find the reparented subtree");
    Require(elements.Children(frame.Id()).size() == 1, "Remove child from old parent index");
    HRESULT threadResult = S_OK;
    std::thread worker([&] {
        ElementInfo info;
        threadResult = child.Describe(info);
    });
    worker.join();
    Require(threadResult == RPC_E_WRONG_THREAD, "Reject cross-thread element access");
    elements.Remove(3);
    ElementInfo info;
    Require(child.Describe(info) == ElementExpired, "Invalidate removed subtree references");
    elements.Add(2, 1, 0, L"Grid", L"Replacement", object.Get());
    Require(Named(elements, L"Replacement").Id() != child.Id(), "Handle reuse creates a new identity");
    elements.Add(10, 11, 0, L"Grid", L"Orphan", object.Get());
    bool rejected = false;
    try {
        elements.Add(11, 10, 0, L"Grid", L"Cycle", object.Get());
    } catch (const std::logic_error&) {
        rejected = true;
    }
    Require(rejected && !elements.ContainsSource(11), "Reject cycles through a missing parent");
    auto transient = Create();
    elements.Add(12, 1, 0, L"Grid", L"Transient", transient.Get());
    transient.Reset();
    elements.Prune();
    Require(!elements.ContainsSource(12), "Prune expired weak references and their indexes");
    elements.Clear();
    elements.ReleaseRetired();
    Require(elements.Find({L"", L"", 0, false}).empty(), "Clear all indexed elements");
    std::puts("PASS: indexed queries, adoption, reparenting, cycles, lifetime and thread affinity");
}

void CheckProperties() {
    ElementRegistry elements;
    auto object =
        Create(L"<Grid Tag=\"120\" Width=\"{Binding Tag, RelativeSource={RelativeSource Self}}\"/>");
    elements.Add(1, 0, 0, L"Grid", L"Bound", object.Get());
    auto element = Named(elements, L"Bound");
    ComPtr<xaml::IFrameworkElement> framework;
    Check(element.Resolve(xaml::FrameworkElementId, reinterpret_cast<void**>(framework.GetAddressOf())),
          "Resolve bound element");
    PropertyStore properties;
    for (unsigned width = 1; width <= 300; ++width) {
        Check(properties.Ensure(element, L"FrameworkElement.Width", std::to_wstring(width)),
              "Update dynamic property through cache eviction");
    }
    Check(framework->put_Width(301), "Simulate native property change");
    Check(properties.Ensure(element, L"FrameworkElement.Width", L"300"), "Skip repeated desired value");
    double width = 0;
    Check(framework->get_Width(&width), "Read unchanged native value");
    Require(width == 301, "Ensure skips redundant writes");
    Check(properties.Set(element, L"FrameworkElement.Width", L"300"), "Reassert desired value");
    Check(framework->get_Width(&width), "Read forced property value");
    Require(width == 300, "Set reasserts the desired value after a native update");
    Check(properties.RestoreAll(), "Restore original binding");
    PropertyValue tag;
    Check(ParseSetter(L"FrameworkElement.Tag", L"200", false, tag), "Parse new binding source");
    Check(framework->put_Tag(tag.value.Get()), "Change restored binding source");
    Check(framework->get_Width(&width), "Read restored bound width");
    Require(width == 200, "Restored binding remains live after cache eviction");
    Check(properties.Ensure(element, L"FrameworkElement.Width", L"80"), "Apply temporary width");
    auto subscription = elements.Subscribe([&](auto change, const auto& removed) {
        if (change == ElementChange::Removing) {
            properties.Retire(removed);
        }
    });
    elements.Remove(1);
    Check(properties.RestoreRetired(), "Restore retired object outside notification");
    Check(framework->get_Width(&width), "Read retired object's restored width");
    Require(width == 200, "Retired object retains its original binding");
    elements.Unsubscribe(subscription);
    std::puts("PASS: dynamic property updates, cache eviction, binding and retired-object restoration");
}

void CheckDock() {
    ElementRegistry elements(TaskbarInstance::IsRootType);
    auto parent = Create(), frame = Create(), tray = Create(), trayRoot = Create();
    elements.Add(1, 0, 0, L"Grid", L"Parent", parent.Get());
    elements.Add(2, 1, 0, L"Taskbar.TaskbarFrame", L"Frame", frame.Get());
    elements.Add(3, 1, 1, L"SystemTray.SystemTrayFrame", L"Tray", tray.Get());
    elements.Add(4, 3, 0, L"Windows.UI.Xaml.Controls.Grid", L"SystemTrayFrameGrid", trayRoot.Get());
    auto left = Named(elements, L"Frame"), right = Named(elements, L"Tray");
    DockGroup group(elements, left, right, [] {});
    auto subscription =
        elements.Subscribe([&](auto change, const auto& element) { group.OnChanged(change, element); });
    Check(group.Apply({}), "Apply Dock layout");
    Require(Column(left) == 1 && Column(right) == 3, "Reserve a separate column between Dock sections");
    ComPtr<xaml::IElementVector> decorations;
    Check(ChildrenOf(parent.Get(), decorations), "Read owned Dock decorations");
    ComPtr<IInspectable> separatorObject;
    Check(decorations->GetAt(1, separatorObject.GetAddressOf()), "Read Dock separator");
    ComPtr<xaml::IFrameworkElement> separator;
    Check(separatorObject->QueryInterface(xaml::FrameworkElementId,
                                          reinterpret_cast<void**>(separator.GetAddressOf())),
          "Resolve separator layout");
    double separatorHeight = 0, separatorWidth = 0;
    int separatorAlignment = 0;
    xaml::Thickness separatorMargin{};
    Check(separator->get_Height(&separatorHeight), "Read separator height");
    Check(separator->get_Width(&separatorWidth), "Read separator width");
    Check(separator->get_HorizontalAlignment(&separatorAlignment), "Read separator alignment");
    Check(separator->get_Margin(&separatorMargin), "Read separator inset");
    Require(separatorMargin.top == 8 && separatorHeight + 2 * separatorMargin.top == 32,
            "Separator keeps equal space above and below within the fixture surface");
    Require(separatorWidth == 3 && separatorAlignment == 1,
            "Separator is thicker and centered in its own column");
    ComPtr<xaml::IUIElement> separatorUi;
    Check(separatorObject->QueryInterface(xaml::UIElementId,
                                          reinterpret_cast<void**>(separatorUi.GetAddressOf())),
          "Resolve separator input behavior");
    BYTE hitTestVisible = TRUE;
    Check(separatorUi->get_IsHitTestVisible(&hitTestVisible), "Read separator hit test flag");
    Require(!hitTestVisible, "Decorative separator never intercepts input");
    elements.Add(2, 1, 2, L"Taskbar.TaskbarFrame", L"Frame", frame.Get());
    elements.Add(3, 1, 3, L"SystemTray.SystemTrayFrame", L"Tray", tray.Get());
    Check(group.Apply({}), "Reapply Dock after element metadata changes");
    Require(Column(left) == 1 && Column(right) == 3, "Preserve layout after retiring updated properties");
    auto unsupportedWeather = Create(L"<Border/>");
    elements.Add(5, 2, 0, L"Taskbar.AugmentedEntryPointButton", L"Weather", unsupportedWeather.Get());
    ComPtr<IInspectable> provider;
    Require(FAILED(GetActivationProvider(Named(elements, L"Weather"), provider)),
            "Weather fixture has no activation provider");
    Check(group.Apply({}), "Keep Dock layout when compact weather is unavailable");
    Check(group.Apply({}), "Keep degraded layout stable on repeated updates");
    Require(Column(left) == 1 && Column(right) == 3, "Weather failure does not break layout");
    elements.Remove(5);
    auto supportedWeather = Create(L"<Button Width=\"216\"/>");
    elements.Add(5, 2, 0, L"Taskbar.AugmentedEntryPointButton", L"Weather", supportedWeather.Get());
    Check(group.Apply({}), "Create compact weather from a supported native source");
    ComPtr<xaml::IFrameworkElement> weather;
    Check(supportedWeather->QueryInterface(xaml::FrameworkElementId,
                                           reinterpret_cast<void**>(weather.GetAddressOf())),
          "Resolve native weather layout");
    ComPtr<xaml::IUIElement> weatherUi;
    Check(supportedWeather->QueryInterface(xaml::UIElementId,
                                           reinterpret_cast<void**>(weatherUi.GetAddressOf())),
          "Resolve native weather visibility");
    double width = 0, opacity = 0;
    int visibility = 1;
    Check(weather->get_Width(&width), "Read hidden native width");
    Check(weatherUi->get_Visibility(&visibility), "Read native visibility");
    Check(weatherUi->get_Opacity(&opacity), "Read native opacity");
    Require(width == 0 && visibility == 0 && opacity == 0,
            "Native weather retains visibility without occupying or painting its original slot");
    Check(group.Restore(), "Restore Dock layout");
    unsigned decorationCount = 1;
    Check(decorations->get_Size(&decorationCount), "Read restored decoration count");
    Require(decorationCount == 0, "Remove background and separator when restoring native Dock");
    Require(Column(left) == 0 && Column(right) == 0, "Restore original columns");
    Check(weather->get_Width(&width), "Read restored native width");
    Check(weatherUi->get_Opacity(&opacity), "Read restored native opacity");
    Require(width == 216 && opacity == 1, "Restore original weather footprint and appearance");
    elements.Unsubscribe(subscription);
    std::puts("PASS: Dock update recovery, optional weather failure and original-layout restoration");
}

void CheckTray() {
    ElementRegistry elements;
    auto object = Create(L"<Grid HorizontalAlignment=\"Left\"><Grid Width=\"0\"/><Grid Width=\"72\"/>"
                         L"<Grid Width=\"72\"><Border Background=\"#40FFFFFF\" CornerRadius=\"4\"/>"
                         L"<Grid><Grid.ColumnDefinitions><ColumnDefinition Width=\"36\"/>"
                         L"<ColumnDefinition Width=\"36\"/></Grid.ColumnDefinitions>"
                         L"<TextBlock Text=\"&#xE701;\" FontFamily=\"Segoe Fluent Icons\" FontSize=\"16\" "
                         L"HorizontalAlignment=\"Center\" VerticalAlignment=\"Center\"/>"
                         L"<Image Grid.Column=\"1\" Width=\"16\" Height=\"16\"/>"
                         L"</Grid></Grid><Grid Width=\"36\"/><Grid Width=\"136\"/>"
                         L"<Grid Width=\"56\" Height=\"20\" Grid.Row=\"1\" HorizontalAlignment=\"Left\"/>"
                         L"<Grid Width=\"12\"/></Grid>");
    elements.Add(1, 0, 0, L"Windows.UI.Xaml.Controls.Grid", L"SystemTrayFrameGrid", object.Get());
    ComPtr<xaml::IElementVector> children;
    Check(ChildrenOf(object.Get(), children), "Read tray fixture children");
    constexpr const wchar_t* names[]{
        L"NotificationAreaIcons",    L"NonActivatableStack", L"ControlCenterButton", L"NotifyIconStack",
        L"NotificationCenterButton", L"GlassDockbarWeather", L"ShowDesktopStack"};
    for (unsigned index = 0; index < std::size(names); ++index) {
        ComPtr<IInspectable> child;
        Check(children->GetAt(index, child.GetAddressOf()), "Read tray fixture child");
        elements.Add(index + 2, 1, index, L"Windows.UI.Xaml.Controls.Grid", names[index], child.Get());
    }
    std::vector<ComPtr<IInspectable>> fixtureParts;
    auto addPart = [&](unsigned id, const wchar_t* parentName, unsigned index, const wchar_t* type,
                       const wchar_t* name) {
        ComPtr<IInspectable> container, child;
        auto parent = Named(elements, parentName);
        ElementInfo info;
        Check(parent.Describe(info), "Describe tray button fixture");
        Check(parent.Resolve(xaml::FrameworkElementId, reinterpret_cast<void**>(container.GetAddressOf())),
              "Resolve tray button fixture");
        ComPtr<xaml::IElementVector> parts;
        Check(ChildrenOf(container.Get(), parts), "Read tray button parts");
        Check(parts->GetAt(index, child.GetAddressOf()), "Read tray button part");
        elements.Add(id, info.source, index, type, name, child.Get());
        fixtureParts.push_back(std::move(child));
    };
    addPart(100, L"ControlCenterButton", 0, L"Windows.UI.Xaml.Controls.Border", L"BackgroundBorder");
    addPart(101, L"ControlCenterButton", 1, L"Windows.UI.Xaml.Controls.Grid", L"IconContent");
    addPart(102, L"IconContent", 0, L"Windows.UI.Xaml.Controls.TextBlock", L"TrayGlyph");
    addPart(103, L"IconContent", 1, L"Windows.UI.Xaml.Controls.Image", L"TrayImage");
    auto root = Named(elements, L"SystemTrayFrameGrid");
    ComPtr<xaml::IUIElement> ui;
    Check(root.Resolve(xaml::UIElementId, reinterpret_cast<void**>(ui.GetAddressOf())),
          "Resolve tray fixture");
    TrayLayout layout(elements, [] {});
    PropertyStore changes;
    auto settle = [&] {
        for (unsigned pass = 0; pass < 5; ++pass) {
            Check(layout.Apply(root, {}), "Apply independent tray rows");
            Check(ui->Measure({1000, 46}), "Measure tray rows");
            Check(ui->Arrange({0, 0, 1000, 46}), "Arrange tray rows");
        }
    };
    auto bounds = [&](const wchar_t* name) {
        ElementBounds value;
        Check(Named(elements, name).Bounds(value), "Read arranged tray bounds");
        return value;
    };
    auto verify = [&](double expectedWidth) {
        auto tray = bounds(L"SystemTrayFrameGrid"), weather = bounds(L"GlassDockbarWeather");
        auto clock = bounds(L"NotificationCenterButton"), first = bounds(L"NonActivatableStack");
        auto last = bounds(L"NotifyIconStack");
        Require(tray.width == expectedWidth, "Tray wraps the widest row");
        Require(clock.x - weather.x - weather.width == 4, "Footer gap stays four DIP");
        Require(tray.height - weather.y - weather.height == 4, "Footer keeps four DIP bottom padding");
        Require(first.y - tray.y == 4 && last.y == first.y,
                "Top row keeps the same four DIP padding as the footer");
        Require(first.y + first.height <= weather.y && weather.y == clock.y, "Centered rows do not overlap");
        auto capsule = bounds(L"BackgroundBorder");
        for (const auto* name : {L"TrayGlyph", L"TrayImage"}) {
            auto icon = bounds(name);
            Require(icon.y >= capsule.y && icon.y + icon.height <= capsule.y + capsule.height,
                    "Native glyph measurement fits the capsule without font overrides");
            Require(icon.x - capsule.x >= 2 && capsule.x + capsule.width - icon.x - icon.width >= 2,
                    "Capsule contains icons horizontally");
        }
        Require(bounds(L"ShowDesktopStack").width == 0, "Show desktop has no remaining layout footprint");
        Require(first.x == weather.x && first.x == tray.x,
                "Both rows share the left edge after the separator gap");
        Require(tray.x + tray.width == std::max(last.x + last.width, clock.x + clock.width),
                "Tray ends at its widest visible row without a hidden tail");
    };
    settle();
    verify(196);
    ComPtr<xaml::IUIElement> desktopUi;
    Check(Named(elements, L"ShowDesktopStack")
              .Resolve(xaml::UIElementId, reinterpret_cast<void**>(desktopUi.GetAddressOf())),
          "Resolve show desktop visuals");
    BYTE desktopHitTest = FALSE;
    int desktopVisibility = 1;
    Check(desktopUi->get_IsHitTestVisible(&desktopHitTest), "Read show desktop input state");
    Check(desktopUi->get_Visibility(&desktopVisibility), "Read show desktop visibility");
    Require(!desktopHitTest && desktopVisibility == 1,
            "Show desktop is collapsed and excluded from mouse input");
    Check(changes.Set(Named(elements, L"NonActivatableStack"), L"FrameworkElement.Width", L"180"),
          "Simulate additional tray icons");
    settle();
    verify(288);
    Check(changes.RestoreAll(), "Restore compact icon row");
    settle();
    verify(196);
    Check(changes.Set(Named(elements, L"GlassDockbarWeather"), L"UIElement.Visibility", L"Collapsed"),
          "Hide optional weather");
    settle();
    Require(bounds(L"SystemTrayFrameGrid").width == 180, "Hidden weather leaves no footer reservation");
    for (const auto* name : {L"NonActivatableStack", L"ControlCenterButton", L"NotifyIconStack"}) {
        Check(changes.Set(Named(elements, name), L"UIElement.Visibility", L"Collapsed"), "Hide upper icons");
    }
    Check(changes.Set(Named(elements, L"NotificationCenterButton"), L"FrameworkElement.Width", L"64"),
          "Simulate short clock content");
    settle();
    Require(bounds(L"SystemTrayFrameGrid").width == 64, "Content wrapping has no fixed minimum width");
    Require(bounds(L"NotificationCenterButton").x == bounds(L"SystemTrayFrameGrid").x,
            "Clock stays left aligned without weather");
    Check(changes.RestoreAll(), "Restore tray fixture content");
    settle();
    verify(196);
    Check(layout.Restore(), "Restore native tray geometry");
    Check(desktopUi->get_IsHitTestVisible(&desktopHitTest), "Read restored show desktop input");
    Check(desktopUi->get_Visibility(&desktopVisibility), "Read restored show desktop visibility");
    Require(desktopHitTest && desktopVisibility == 0, "Restore native show desktop behavior on disable");
    ComPtr<xaml::IFrameworkElement> original;
    Check(root.Resolve(xaml::FrameworkElementId, reinterpret_cast<void**>(original.GetAddressOf())),
          "Resolve restored tray");
    double width = 0;
    Check(original->get_Width(&width), "Read restored automatic width");
    Require(std::isnan(width), "Restore the native automatic width");
    for (const auto* name : names) {
        ComPtr<xaml::IFrameworkElement> child;
        Check(Named(elements, name)
                  .Resolve(xaml::FrameworkElementId, reinterpret_cast<void**>(child.GetAddressOf())),
              "Resolve restored tray child");
        xaml::Thickness margin{};
        Check(child->get_Margin(&margin), "Read restored tray margin");
        Require(margin.left == 0 && margin.top == 0 && margin.right == 0 && margin.bottom == 0,
                "Restore original child offsets");
    }
    std::puts("PASS: independent tray rows, content growth, hidden weather and layout restoration");
}

void CheckMaterialInterop() {
    struct Window {
        HWND handle = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"Glass material check", WS_POPUP, 0, 0,
                                      208, 128, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        ~Window() {
            if (handle)
                DestroyWindow(handle);
        }
    } window;
    Require(window.handle != nullptr, "Create hidden material host");
    auto border = Create(L"<Border Width=\"208\" Height=\"128\" Background=\"White\"/>");
    ComPtr<xaml::IFrameworkElement> framework;
    Check(
        border->QueryInterface(xaml::FrameworkElementId, reinterpret_cast<void**>(framework.GetAddressOf())),
        "Get a different interface for the same background");
    MaterialSurface surface;
    material::win32::SurfacePlacement placement{window.handle, 0, 0, 208, 128, 18};
    for (IInspectable* target : {border.Get(), static_cast<IInspectable*>(framework.Get()), border.Get()}) {
        Check(surface.Apply(target, placement), "Attach material through a generic XAML interface");
        Check(surface.Restore(), "Detach and release hidden material resources");
    }
    std::puts("PASS: material accepts different COM interfaces and restores repeated attachments");
}

void CheckOverflowStandby() {
    ElementRegistry elements;
    auto border = Create(L"<Border Width=\"208\" Height=\"128\" Background=\"White\"/>");
    elements.Add(1, 0, 0, L"Windows.UI.Xaml.Controls.Border", L"OverflowFlyoutBackgroundBorder",
                 border.Get());
    auto background = Named(elements, L"OverflowFlyoutBackgroundBorder");
    PropertyValue fill, color;
    Check(ParseSetter(L"Border.Background", L"Transparent", false, fill), "Resolve popup background");
    Check(ParseSetter(L"SolidColorBrush.Color", L"White", false, color), "Resolve brush color");
    auto readBrush = [&] {
        ComPtr<IInspectable> brush;
        Check(background.Read(fill.property.Get(), brush), "Read popup fill");
        return brush;
    };
    auto original = readBrush();
    OverflowSurface surface(background, [] {});
    Check(surface.Apply({}), "Prepare popup before its window is visible");
    auto standby = readBrush();
    ComPtr<xaml::IDependencyObject> brush;
    Check(standby->QueryInterface(xaml::DependencyObjectId, reinterpret_cast<void**>(brush.GetAddressOf())),
          "Resolve standby brush");
    ComPtr<IInspectable> boxed;
    Check(brush->GetValue(color.property.Get(), boxed.GetAddressOf()), "Read standby tint");
    ComPtr<ABI::Windows::Foundation::IReference<ABI::Windows::UI::Color>> value;
    Check(boxed.As(&value), "Unbox standby tint");
    ABI::Windows::UI::Color tint{};
    Check(value->get_Value(&tint), "Get standby color");
    Require(tint.A > 0 && tint.A <= 32, "Waiting for glass never displays an opaque native fill");
    for (unsigned pass = 0; pass < 3; ++pass) {
        Check(surface.Apply({}), "Keep hidden popup prepared");
        Require(readBrush() == standby, "Hidden updates reuse the same lightweight fill");
    }
    Check(surface.Restore(), "Disable popup styling");
    Require(readBrush() == original && !surface.Styled(), "Only disable restores the original background");
    std::puts("PASS: popup standby stays translucent, reuses its brush and restores native fill on disable");
}

void CheckPopupLayout() {
    for (int slide : {0, 114, 355}) {
        ElementRegistry tree;
        auto markup = L"<Grid><Grid Width=\"384\" Height=\"355\"><Grid.RenderTransform>"
                      L"<TranslateTransform Y=\"" +
                      std::to_wstring(slide) +
                      L"\"/>"
                      L"</Grid.RenderTransform><Grid Width=\"360\" Height=\"335\" "
                      L"Margin=\"12,8,12,12\"/></Grid></Grid>";
        auto outer = Create(markup.c_str());
        ComPtr<IInspectable> root;
        ComPtr<xaml::IElementVector> children;
        ComPtr<IInspectable> panel;
        Check(ChildrenOf(outer.Get(), children), "Resolve panel page");
        Check(children->GetAt(0, root.GetAddressOf()), "Resolve animated root");
        Check(ChildrenOf(root.Get(), children), "Resolve animated panel parent");
        Check(children->GetAt(0, panel.GetAddressOf()), "Resolve animated panel");
        tree.Add(1, 0, 0, L"Windows.UI.Xaml.Controls.Grid", L"Root", root.Get());
        tree.Add(2, 1, 0, L"Windows.UI.Xaml.Controls.Grid", L"Panel", panel.Get());
        ComPtr<xaml::IUIElement> ui;
        Check(outer->QueryInterface(xaml::UIElementId, reinterpret_cast<void**>(ui.GetAddressOf())),
              "Resolve animation root UI");
        Check(ui->Measure({384, 355}), "Measure animated panel");
        Check(ui->Arrange({0, 0, 384, 355}), "Arrange animated panel");
        ElementBounds resting;
        Check(Named(tree, L"Panel").Bounds(resting, Named(tree, L"Root")), "Resolve resting panel bounds");
        Require(resting.x == 12 && resting.y == 8 && resting.width == 360 && resting.height == 335,
                "Panel anchoring and size remain independent of the slide transform");
        xaml::Point position{};
        Check(PositionOf(panel.Get(), position), "Read animated sampling position");
        Require(position.x == 12 && position.y == 8 + slide,
                "Background sampling follows partial and fully closed slide transforms");
        PositionObserver observer;
        Check(observer.Attach(panel.Get(), [](xaml::Point) { return S_OK; }),
              "Subscribe to animation frame positions");
        observer.Reset();
        Check(observer.Attach(panel.Get(), [](xaml::Point) { return S_OK; }), "Resubscribe after detach");
        observer.Reset();
        observer.Reset();
    }
    for (int scale : {1, 2}) {
        RECT monitor{-1920 * scale, 0, 0, 1080 * scale};
        SIZE panel{360 * scale, 335 * scale};
        POINT anchor{-800 * scale, 1020 * scale};
        POINT placed = window::PlaceAbove(anchor, panel, monitor, 8 * scale);
        Require(placed.x + panel.cx / 2 == anchor.x && placed.y + panel.cy == anchor.y - 8 * scale,
                "Popup centers on its button with a fixed gap across monitor origins and DPI");
        anchor.x = -5 * scale;
        placed = window::PlaceAbove(anchor, panel, monitor, 8 * scale);
        Require(placed.x >= monitor.left && placed.x + panel.cx <= monitor.right,
                "Popup remains inside its monitor near the screen edge");
    }
    ElementRegistry elements;
    auto grid = Create(L"<Grid Width=\"360\" Height=\"335\" Background=\"White\"/>");
    elements.Add(1, 0, 0, L"Windows.UI.Xaml.Controls.Grid", L"ControlCenterRegion", grid.Get());
    auto element = Named(elements, L"ControlCenterRegion");
    PropertyValue fill;
    Check(ParseSetter(L"Grid.Background", L"Transparent", false, fill), "Resolve quick settings fill");
    ComPtr<IInspectable> original, standby, current;
    Check(element.Read(fill.property.Get(), original), "Read original panel brush");
    PopupGlass surface(element, [] {});
    Check(surface.Apply(nullptr, nullptr, 18), "Prepare hidden quick settings");
    Check(element.Read(fill.property.Get(), standby), "Read prepared panel brush");
    Require(standby != original, "Pending popup replaces the opaque background");
    Check(surface.Apply(nullptr, nullptr, 18), "Repeat hidden panel update");
    Check(element.Read(fill.property.Get(), current), "Read reused panel brush");
    Require(current == standby, "Hidden popup updates retain their brush");
    Check(surface.Restore(), "Restore quick settings properties");
    Check(element.Read(fill.property.Get(), current), "Read restored panel brush");
    Require(current == original, "Disabling quick settings restores original brush identity");
    std::puts("PASS: popup anchors respect DPI/monitor edges; hidden glass restores original properties");
}

void CheckTrayIcons() {
    ElementRegistry elements;
    auto rootObject = Create(L"<Grid HorizontalAlignment=\"Left\"><StackPanel Orientation=\"Horizontal\">"
                             L"<Grid Width=\"26\"/></StackPanel></Grid>");
    elements.Add(1, 0, 0, L"Windows.UI.Xaml.Controls.Grid", L"SystemTrayFrameGrid", rootObject.Get());
    std::vector<ComPtr<IInspectable>> parts{rootObject};
    auto add = [&](unsigned source, unsigned parent, unsigned index, const wchar_t* type,
                   const wchar_t* name) {
        ComPtr<xaml::IElementVector> children;
        ComPtr<IInspectable> child;
        Check(ChildrenOf(parts[parent - 1].Get(), children), "Read icon template children");
        Check(children->GetAt(index, child.GetAddressOf()), "Read icon template part");
        elements.Add(source, parent, index, type, name, child.Get());
        if (parts.size() < source)
            parts.resize(source);
        parts[source - 1] = std::move(child);
    };
    add(2, 1, 0, L"Windows.UI.Xaml.Controls.StackPanel", L"NonActivatableStack");
    add(3, 2, 0, L"SystemTray.IconView", L"SystemTrayIcon");
    TrayLayout layout(elements, [] {});
    auto subscription =
        elements.Subscribe([&](auto change, const auto& element) { layout.OnChanged(change, element); });
    ComPtr<xaml::IUIElement> ui;
    Check(rootObject->QueryInterface(xaml::UIElementId, reinterpret_cast<void**>(ui.GetAddressOf())),
          "Resolve dynamic icon fixture");
    auto settle = [&] {
        for (unsigned pass = 0; pass < 4; ++pass) {
            Check(layout.Apply(Named(elements, L"SystemTrayFrameGrid"), {}), "Apply rebuilt icon template");
            Check(ui->Measure({1000, 46}), "Measure dynamic icon");
            Check(ui->Arrange({0, 0, 1000, 46}), "Arrange dynamic icon");
        }
    };
    auto bounds = [&](const wchar_t* name) {
        ElementBounds value;
        Check(Named(elements, name).Bounds(value), "Read icon template bounds");
        return value;
    };
    constexpr const wchar_t* contents[]{L"SystemTray.ImageIconContent", L"SystemTray.LanguageTextIconContent",
                                        L"SystemTray.LanguageImageIconContent", L"SystemTray.TextIconContent",
                                        L"SystemTray.BatteryIconContent"};
    for (const auto* host :
         {L"SystemTray.IconView", L"SystemTray.NotifyIconView", L"SystemTray.ChevronIconView"}) {
        elements.Add(3, 2, 0, host, L"SystemTrayIcon", parts[2].Get());
        for (const auto* content : contents) {
            bool image = std::wstring_view(content).find(L"Image") != std::wstring_view::npos;
            bool compact = std::wstring_view(content) == L"SystemTray.TextIconContent";
            std::wstring markup = L"<Grid><Border/><Grid><Grid Margin=\"4,0,0,0\">"
                                  L"<Grid Width=\"44\"><Grid Width=\"44\">";
            markup += image     ? L"<Image Width=\"16\" Height=\"16\"/>"
                      : compact ? L"<Grid HorizontalAlignment=\"Center\" VerticalAlignment=\"Center\">"
                                  L"<TextBlock Text=\"&#xE701;\" FontFamily=\"Segoe Fluent Icons\" "
                                  L"FontSize=\"16\"/></Grid>"
                                : L"<Grid HorizontalAlignment=\"Center\" "
                                  L"VerticalAlignment=\"Center\"><TextBlock Text=\"ENG\" "
                                  L"FontSize=\"14\"/></Grid>";
            markup += L"</Grid></Grid></Grid></Grid></Grid>";
            auto replacement = Create(markup.c_str());
            ComPtr<xaml::IElementVector> children;
            Check(ChildrenOf(parts[2].Get(), children), "Read icon host children");
            elements.Remove(4);
            unsigned childCount = 0;
            Check(children->get_Size(&childCount), "Read icon template count");
            if (childCount)
                Check(children->RemoveAt(0), "Remove retired icon template");
            Check(children->Append(replacement.Get()), "Attach replacement icon template");
            add(4, 3, 0, L"Windows.UI.Xaml.Controls.Grid", L"ContainerGrid");
            add(5, 4, 0, L"Windows.UI.Xaml.Controls.Border", L"BackgroundBorder");
            add(6, 4, 1, L"Windows.UI.Xaml.Controls.ContentPresenter", L"ContentPresenter");
            add(7, 6, 0, L"Windows.UI.Xaml.Controls.Grid", L"ContentGrid");
            add(8, 7, 0, content, L"IconContent");
            add(9, 8, 0, L"Windows.UI.Xaml.Controls.Grid", L"ContainerGrid");
            add(10, 9, 0, image ? L"Windows.UI.Xaml.Controls.Image" : L"SystemTray.AdaptiveTextBlock",
                L"Icon");
            if (!image)
                add(11, 10, 0, L"Windows.UI.Xaml.Controls.TextBlock", L"InnerTextBlock");
            settle();
            auto capsule = bounds(L"BackgroundBorder"), icon = bounds(L"Icon");
            auto visualOf = [&](const Element& element) {
                ComPtr<IInspectable> object, visual;
                ComPtr<ABI::Windows::UI::Composition::IVisual> result;
                Check(element.Resolve(IID_PPV_ARGS(object.GetAddressOf())), "Resolve scaled glyph");
                Check(VisualOf(object.Get(), visual), "Get glyph visual");
                Check(visual.As(&result), "Query glyph visual");
                return result;
            };
            auto visual = visualOf(Named(elements, L"Icon"));
            ABI::Windows::Foundation::Numerics::Vector3 scale{}, center{};
            Check(visual->get_Scale(&scale), "Read glyph scale");
            Check(visual->get_CenterPoint(&center), "Read glyph center");
            Require(std::abs(icon.height * scale.Y - 14) < 0.01,
                    "Whole native glyph renders at the target size without resizing its text");
            Require(std::abs(center.X - icon.width / 2) < 0.01 &&
                        std::abs(center.Y - icon.height / 2) < 0.01 && scale.X == scale.Y,
                    "Glyph scaling preserves its aspect ratio and center");
            Require(std::abs(capsule.x + capsule.width / 2 - icon.x - icon.width / 2) <= 0.5,
                    "Image, language, text and battery content share the capsule center after replacement");
            Require(std::abs(capsule.y + capsule.height / 2 - icon.y - icon.height / 2) <= 0.5,
                    "All icon variants stay vertically centered");
            Require(icon.width * scale.X <= capsule.width + 0.01 &&
                        icon.height * scale.Y <= capsule.height - 4 + 0.01,
                    "Long language labels fit and icons keep vertical capsule padding");
            Require(bounds(L"SystemTrayIcon").width >= 26, "Compact icon cells retain their minimum size");
            if (compact) {
                PropertyStore nativeState;
                Check(nativeState.Set(Named(elements, L"IconContent"), L"FrameworkElement.Width", L"24"),
                      "Simulate native IME click expanding its content");
                PropertyValue font;
                ComPtr<IInspectable> currentFont;
                double fontSize = 0;
                Check(ParseSetter(L"TextBlock.FontSize", L"16", false, font), "Resolve native font property");
                for (int size : {12, 16, 12, 16}) {
                    Check(nativeState.Set(Named(elements, L"InnerTextBlock"), L"TextBlock.FontSize",
                                          std::to_wstring(size)),
                          "Simulate native glyph state change");
                    Check(nativeState.Set(Named(elements, L"Icon"), L"FrameworkElement.Width",
                                          std::to_wstring(size)),
                          "Simulate native glyph measurement");
                    settle();
                    Check(Named(elements, L"InnerTextBlock").Read(font.property.Get(), currentFont),
                          "Read live font");
                    Check(DoubleValue(currentFont.Get(), fontSize), "Read live font size");
                    Require(fontSize == size, "Native text and adaptive measurement retain the same font");
                    Require(bounds(L"SystemTrayIcon").width == 26,
                            "Changing IME state preserves the compact button width");
                    auto text = bounds(L"InnerTextBlock"), wrapper = bounds(L"Icon");
                    Require(text.width <= wrapper.width && text.height <= wrapper.height,
                            "Full native glyph fits its measured wrapper after state changes");
                    Check(visual->get_Scale(&scale), "Read updated glyph scale");
                    Require(std::abs(wrapper.height * scale.Y - 14) < 0.01,
                            "Native size changes retain a constant rendered glyph size");
                }
                Check(layout.Restore(), "Release content scaling and cell styles");
                Check(visual->get_Scale(&scale), "Read restored glyph scale");
                Require(scale.X == 1 && scale.Y == 1 && scale.Z == 1,
                        "Disable restores the original composition transform");
                Check(Named(elements, L"InnerTextBlock").Read(font.property.Get(), currentFont),
                      "Read native font");
                Check(DoubleValue(currentFont.Get(), fontSize), "Read restored native font size");
                Require(fontSize == 16,
                        "Restoration keeps the latest native state, not a stale initial font");
                Check(nativeState.RestoreAll(), "Restore simulated IME state");
            }
            if (!image && !compact) {
                Check(layout.Restore(), "Restore dynamic icon template");
                ComPtr<xaml::IFrameworkElement> restored;
                Check(parts[7]->QueryInterface(xaml::FrameworkElementId,
                                               reinterpret_cast<void**>(restored.GetAddressOf())),
                      "Resolve restored language content");
                double width = 0;
                Check(restored->get_Width(&width), "Read native language width");
                Require(width == 44, "Restore the original native language width");
            }
        }
    }
    Check(layout.Restore(), "Restore dynamic icon fixtures");
    elements.Unsubscribe(subscription);
    std::puts("PASS: rebuilt image/language/text/battery templates, notification icons and capsule centers");
}

void CheckActivation() {
    ElementRegistry elements(TaskbarInstance::IsRootType);
    auto root = Create(), first = Create(L"<Button/>"), replacement = Create(L"<Button/>");
    elements.Add(1, 0, 0, L"Taskbar.TaskbarFrame", L"Frame", root.Get());
    elements.Add(2, 1, 0, L"Button", L"Source", first.Get());
    auto old = Named(elements, L"Source");
    ComPtr<IInspectable> provider;
    Check(GetActivationProvider(old, provider), "Resolve current button provider");
    Require(provider != nullptr, "Button supports activation");
    auto previous = provider;
    elements.Remove(2);
    Require(GetActivationProvider(old, provider) == ElementExpired && !provider,
            "Expired element clears a previously resolved provider");
    Require(ActivateElement(old) == ElementExpired, "Never activate a retired control");
    elements.Add(2, 1, 0, L"Button", L"Source", replacement.Get());
    Check(GetActivationProvider(Named(elements, L"Source"), provider), "Resolve replacement button provider");
    Require(provider && provider != previous, "Recreated controls use their current activation provider");
    std::puts("PASS: activation resolves current controls and rejects retired identities");
}

class DiagnosticFixture final : public IXamlDiagnostics, public DiagnosticsRuntime {
public:
    std::unordered_map<InstanceHandle, ComPtr<IInspectable>> objects;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** value) override {
        if (!value)
            return E_POINTER;
        constexpr IID runtime = {
            0x735941a2, 0x3ee3, 0x495a, {0x8d, 0xa9, 0x97, 0x26, 0x27, 0x00, 0x30, 0x75}};
        *value = nullptr;
        if (id == IID_IUnknown || id == __uuidof(IXamlDiagnostics))
            *value = static_cast<IXamlDiagnostics*>(this);
        else if (id == runtime)
            *value = static_cast<DiagnosticsRuntime*>(this);
        if (!*value)
            return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++m_refs;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        auto count = --m_refs;
        if (!count)
            delete this;
        return count;
    }
    HRESULT STDMETHODCALLTYPE GetIInspectableFromHandle(InstanceHandle handle,
                                                        IInspectable** value) override {
        *value = nullptr;
        auto found = objects.find(handle);
        return found == objects.end() ? HRESULT_FROM_WIN32(ERROR_NOT_FOUND) : found->second.CopyTo(value);
    }
    HRESULT STDMETHODCALLTYPE UnregisterInstance(InstanceHandle handle) override {
        objects.erase(handle);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDispatcher(IInspectable**) override {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE GetUiLayer(IInspectable**) override {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE GetApplication(IInspectable**) override {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE GetHandleFromIInspectable(IInspectable*, InstanceHandle*) override {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE HitTest(RECT, unsigned*, InstanceHandle**) override {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE RegisterInstance(IInspectable*, InstanceHandle*) override {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE GetInitializationData(BSTR*) override {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE TryGetDispatcherQueueForObject(InstanceHandle, void**) override {
        return E_NOTIMPL;
    }

private:
    ULONG m_refs = 1;
};

void CheckDiagnosticReplay() {
    ComPtr<DiagnosticFixture> diagnostics;
    diagnostics.Attach(new DiagnosticFixture());
    diagnostics->objects.emplace(1, Create());
    diagnostics->objects.emplace(2, Create());
    auto& dispatcher = UiDispatcher::Current();
    VisualElement root{};
    root.Handle = 1;
    root.Type = const_cast<wchar_t*>(L"Taskbar.TaskbarFrame");
    VisualElement child{};
    child.Handle = 2;
    child.Type = const_cast<wchar_t*>(L"Windows.UI.Xaml.Controls.Grid");
    dispatcher.OnTreeChange(diagnostics.Get(), {0, 1, 0}, root, Add);
    dispatcher.OnTreeChange(diagnostics.Get(), {1, 2, 0}, child, Add);
    dispatcher.OnTreeChange(diagnostics.Get(), {1, 2, 0}, child, Remove);
    Check(UiDispatcher::ClearElements(), "Detach diagnostic observation");
    Require(!diagnostics->objects.contains(2), "Removed native objects release their diagnostic cache");
    Require(diagnostics->objects.contains(1), "Stopping observation preserves live native handles");
    dispatcher.OnTreeChange(diagnostics.Get(), {0, 1, 0}, root, Add);
    auto status = UiDispatcher::Configure(Request{});
    Require(status.elements == 1, "A later subscription can resolve replayed native handles");
    Check(UiDispatcher::ClearElements(), "Detach replayed observation");
    std::puts("PASS: stopping diagnostics preserves live handles while retiring removed objects");
}

void CheckDispatcher() {
    UiDispatcher::Current();
    std::thread([] {
        HRESULT hr = RoInitialize(RO_INIT_SINGLETHREADED);
        UiDispatcher::Current();
        if (SUCCEEDED(hr))
            RoUninitialize();
    }).join();
    auto status = UiDispatcher::Configure(Request{});
    Check(status.result, "Query Dock after a temporary UI thread exits");
    Require(status.failures == 0, "Expired UI routes do not poison live Dock requests");
    std::puts("PASS: live Dock queries survive temporary UI thread shutdown");
}

void CheckTexture() {
    using material::d3d11::Texture;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    Check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                            nullptr, 0, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr,
                            context.GetAddressOf()),
          "Create GPU check device");
    Texture source, output;
    Check(source.Reserve(device.Get(), 513, 19), "Reserve crop capacity");
    auto* allocation = source.Resource();
    for (unsigned width = 514; width <= 639; ++width) {
        Check(source.Reserve(device.Get(), width, 19), "Reuse crop allocation");
        Require(source.Resource() == allocation, "Small crop changes reuse the same GPU texture");
    }
    Require(source.Reserve(device.Get(), 0, 19) == E_INVALIDARG, "Reject empty crop");
    Check(source.Reserve(device.Get(), 37, 19), "Shrink oversized crop capacity");
    Require(source.Width() == 128, "Release excess crop capacity");
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    using namespace glass::material::shaders;
    Check(device->CreateVertexShader(BackdropVertexShader, sizeof(BackdropVertexShader), nullptr,
                                     vertex.GetAddressOf()),
          "Create backdrop vertex shader");
    Check(device->CreatePixelShader(BackdropPixelShader, sizeof(BackdropPixelShader), nullptr,
                                    pixel.GetAddressOf()),
          "Create backdrop pixel shader");
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = 4 * sizeof(float);
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> constants;
    Check(device->CreateBuffer(&desc, nullptr, constants.GetAddressOf()), "Create crop constants");
    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    ComPtr<ID3D11SamplerState> sampler;
    Check(device->CreateSamplerState(&samplerDesc, sampler.GetAddressOf()), "Create crop sampler");
    for (SIZE size : {SIZE{37, 19}, SIZE{41, 21}, SIZE{25, 17}}) {
        Check(source.Reserve(device.Get(), size.cx, size.cy), "Reuse partially filled texture");
        Check(output.Resize(device.Get(), size.cx, size.cy), "Size cropped output");
        float clear[]{1, 0, 1, 1};
        context->ClearRenderTargetView(source.Target(), clear);
        std::vector<unsigned> pixels(size.cx * size.cy);
        for (LONG y = 0; y < size.cy; ++y) {
            for (LONG x = 0; x < size.cx; ++x) {
                pixels[y * size.cx + x] = 0xff200000u | (y * 3u << 8) | (x * 3u);
            }
        }
        D3D11_BOX box{0, 0, 0, static_cast<UINT>(size.cx), static_cast<UINT>(size.cy), 1};
        context->UpdateSubresource(source.Resource(), 0, &box, pixels.data(), size.cx * sizeof(unsigned), 0);
        float crop[]{static_cast<float>(size.cx) / source.Width(),
                     static_cast<float>(size.cy) / source.Height(), 0.5f / source.Width(),
                     0.5f / source.Height()};
        context->UpdateSubresource(constants.Get(), 0, nullptr, crop, 0, 0);
        auto* target = output.Target();
        auto* view = source.View();
        D3D11_VIEWPORT viewport{0, 0, static_cast<float>(size.cx), static_cast<float>(size.cy), 0, 1};
        context->RSSetViewports(1, &viewport);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vertex.Get(), nullptr, 0);
        context->PSSetShader(pixel.Get(), nullptr, 0);
        context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
        context->PSSetSamplers(0, 1, sampler.GetAddressOf());
        context->PSSetShaderResources(0, 1, &view);
        context->OMSetRenderTargets(1, &target, nullptr);
        context->Draw(3, 0);
        view = nullptr;
        context->PSSetShaderResources(0, 1, &view);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        D3D11_TEXTURE2D_DESC readDesc{};
        output.Resource()->GetDesc(&readDesc);
        readDesc.BindFlags = 0;
        readDesc.Usage = D3D11_USAGE_STAGING;
        readDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> readback;
        Check(device->CreateTexture2D(&readDesc, nullptr, readback.GetAddressOf()), "Create readback");
        context->CopyResource(readback.Get(), output.Resource());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        Check(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Read cropped pixels");
        bool matches = true;
        for (LONG y = 0; y < size.cy; ++y) {
            auto* row = reinterpret_cast<const unsigned*>(static_cast<const BYTE*>(mapped.pData) +
                                                          y * mapped.RowPitch);
            for (LONG x = 0; x < size.cx; ++x) {
                matches &= row[x] == pixels[y * size.cx + x];
            }
        }
        context->Unmap(readback.Get(), 0);
        Require(matches, "Cropped pixels exclude unused texture capacity without scaling or edge bleed");
    }
    context->ClearState();
    std::puts("PASS: 127 crop widths share one allocation; GPU crop pixels match at three sizes");
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    HRESULT initialized = RoInitialize(RO_INIT_SINGLETHREADED);
    if (FAILED(initialized)) {
        return 1;
    }
    int result = 0;
    try {
        CheckGlassAppearance();
        auto manager = InitializeXaml();
        CheckRegistry();
        CheckProperties();
        CheckDock();
        CheckTray();
        CheckMaterialInterop();
        CheckOverflowStandby();
        CheckPopupLayout();
        CheckTrayIcons();
        CheckActivation();
        CheckDispatcher();
        CheckDiagnosticReplay();
        CheckTexture();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        result = 1;
    }
    RoUninitialize();
    return result;
}
