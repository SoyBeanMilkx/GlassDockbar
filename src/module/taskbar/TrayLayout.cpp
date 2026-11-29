#include "TrayLayout.h"
#include "DockLayout.h"
#include "LayoutError.h"
#include "module/xaml/XamlGeometry.h"
#include "diag/Log.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace glass {
namespace {

bool AncestorNamed(const ElementRegistry& elements, ElementId id, const wchar_t* name) {
    for (unsigned depth = 0; id && depth < 32; ++depth) {
        ElementInfo info;
        if (FAILED(elements.Get(id).Describe(info))) {
            break;
        }
        if (info.name == name) {
            return true;
        }
        id = info.parent;
    }
    return false;
}

void Height(std::vector<StyleRule>& styles, double height) {
    styles.push_back({L"FrameworkElement.Height", std::to_wstring(height)});
    styles.push_back({L"FrameworkElement.MinHeight", L"0"});
    styles.push_back({L"FrameworkElement.MaxHeight", std::to_wstring(height)});
    styles.push_back({L"FrameworkElement.VerticalAlignment", L"Center"});
}

bool IconView(const std::wstring& type) {
    return type == L"SystemTray.IconView" || type == L"SystemTray.ChevronIconView" ||
           type == L"SystemTray.NotifyIconView";
}

bool IconContent(const std::wstring& type) {
    return type == L"SystemTray.ImageIconContent" || type == L"SystemTray.LanguageImageIconContent" ||
           type == L"SystemTray.TextIconContent" || type == L"SystemTray.LanguageTextIconContent" ||
           type == L"SystemTray.BatteryIconContent";
}

bool Glyph(const std::wstring& type) {
    return type == L"SystemTray.AdaptiveTextBlock" || type == L"Windows.UI.Xaml.Controls.Image";
}

bool NativeContent(const ElementRegistry& elements, ElementId id) {
    for (unsigned depth = 0; id && depth < 32; ++depth) {
        ElementInfo info;
        if (FAILED(elements.Get(id).Describe(info)))
            break;
        if (IconContent(info.type))
            return true;
        id = info.parent;
    }
    return false;
}

bool Clock(const std::wstring& name) {
    return name == L"NotificationCenterButton" || name == L"SecondaryClockStack";
}

int IconOrder(const std::wstring& name) {
    if (name == L"NotificationAreaIcons")
        return 0;
    if (name == L"MainStack")
        return 1;
    if (name == L"NonActivatableStack")
        return 2;
    if (name == L"ControlCenterButton")
        return 4;
    return name == L"NotifyIconStack" ? 5 : 3;
}

double Width(const Element& element) {
    ComPtr<xaml::IUIElement> object;
    int visibility = 1;
    ElementSize size;
    if (FAILED(element.Resolve(xaml::UIElementId, reinterpret_cast<void**>(object.GetAddressOf()))) ||
        FAILED(object->get_Visibility(&visibility)) || visibility || FAILED(element.Size(size)))
        return 0;
    return std::isfinite(size.width) ? std::max(0.0, size.width) : 0;
}

std::vector<StyleRule> TrayStyles(const ElementRegistry& elements, const Element& element, ElementId root,
                                  const TrayMetrics& metrics, bool stack) {
    ElementInfo info;
    if (FAILED(element.Describe(info))) {
        return {};
    }
    if (AncestorNamed(elements, element.Id(), L"GlassDockbarWeather")) {
        return {};
    }
    if (AncestorNamed(elements, element.Id(), L"ShowDesktopStack")) {
        if (info.name == L"ShowDesktopStack") {
            return {{L"UIElement.Visibility", L"Collapsed"}, {L"UIElement.IsHitTestVisible", L"False"},
                    {L"FrameworkElement.Width", L"0"},       {L"FrameworkElement.MinWidth", L"0"},
                    {L"FrameworkElement.MaxWidth", L"0"},    {L"FrameworkElement.Margin", L"0"}};
        }
        return {};
    }
    double contentHeight = metrics.height - 2 * metrics.verticalPadding;
    double icons = contentHeight - metrics.clock;
    if (element.Id() == root) {
        auto padding = std::to_wstring(metrics.verticalPadding);
        auto insets = std::to_wstring(metrics.horizontalPadding) + L"," + padding;
        std::vector<StyleRule> styles{
            {L"FrameworkElement.Height", std::to_wstring(metrics.height)},
            {L"FrameworkElement.VerticalAlignment", L"Top"},
            {L"FrameworkElement.MinWidth", L"0"},
            {stack ? L"StackPanel.Padding" : L"Grid.Padding", insets + L"," + insets},
            {stack ? L"StackPanel.BorderThickness" : L"Grid.BorderThickness", L"0"}};
        if (stack) {
            styles.push_back({L"StackPanel.Orientation", L"Horizontal"});
            styles.push_back({L"StackPanel.Spacing", L"0"});
        }
        return styles;
    }
    bool clock = AncestorNamed(elements, element.Id(), L"NotificationCenterButton") ||
                 AncestorNamed(elements, element.Id(), L"SecondaryClockStack");
    std::vector<StyleRule> styles;
    if (info.parent == root) {
        if (!stack) {
            styles = {{L"Grid.Row", clock ? L"1" : L"0"}, {L"Grid.Column", L"0"},
                      {L"Grid.ColumnSpan", L"1"}, {L"Grid.RowSpan", L"1"}};
        }
        styles.push_back({L"FrameworkElement.HorizontalAlignment", L"Left"});
    }
    if (info.type == L"Windows.UI.Xaml.Controls.TextBlock") {
        if (clock) {
            styles.push_back({L"TextBlock.FontSize", L"13"});
            styles.push_back({L"TextBlock.LineHeight", L"17"});
            styles.push_back({L"FrameworkElement.VerticalAlignment", L"Center"});
            if (info.name == L"TimeInnerTextBlock") {
                styles.push_back({L"FrameworkElement.Margin", L"0,0,6,0"});
            }
        }
        return styles;
    }
    if (Glyph(info.type)) {
        return styles;
    }
    if (info.type.starts_with(L"Windows.UI.Composition.") ||
        info.type == L"Windows.UI.Xaml.Shapes.Rectangle") {
        return styles;
    }
    if (info.type == L"Windows.UI.Xaml.Controls.Border") {
        if (info.name == L"BackgroundBorder") {
            Height(styles, clock ? metrics.clock : icons);
            styles.push_back({L"FrameworkElement.Margin", L"1,0,1,0"});
        }
        return styles;
    }
    ElementInfo parent;
    bool hasParent = SUCCEEDED(elements.Get(info.parent).Describe(parent));
    bool inner = hasParent && IconContent(parent.type) && info.name == L"ContainerGrid";
    if (!clock && NativeContent(elements, info.parent)) {
        if (inner) {
            styles = {{L"FrameworkElement.Width", L"Auto"},
                      {L"FrameworkElement.MinWidth", L"0"},
                      {L"FrameworkElement.Margin", L"0"},
                      {L"FrameworkElement.HorizontalAlignment", L"Center"},
                      {L"FrameworkElement.VerticalAlignment", L"Center"}};
        }
        return styles;
    }
    Height(styles, clock ? metrics.clock : icons);
    styles.push_back({L"FrameworkElement.MinWidth",
                      !clock && IconView(info.type) ? std::to_wstring(metrics.iconWidth) : L"0"});
    bool contentGrid = info.type == L"Windows.UI.Xaml.Controls.Grid" &&
                       (info.name == L"ContentGrid" || (info.name == L"ContainerGrid" && hasParent &&
                                                        (IconView(parent.type) || IconContent(parent.type))));
    if (!clock && (IconContent(info.type) || contentGrid)) {
        styles.push_back({L"FrameworkElement.Width", L"Auto"});
        auto inset = std::to_wstring(metrics.iconPadding + 1);
        styles.push_back({L"FrameworkElement.Margin",
                          info.name == L"ContentGrid" ? inset + L",0," + inset + L",0" : L"0"});
        styles.push_back({L"FrameworkElement.HorizontalAlignment", L"Stretch"});
    }
    if (IconView(info.type)) {
        styles.push_back({L"FrameworkElement.Width", L"Auto"});
        if (!clock) {
            styles.push_back({L"FrameworkElement.Margin", L"1,0,1,0"});
        }
    }
    if (clock && info.type == L"Windows.UI.Xaml.Controls.StackPanel") {
        styles.push_back({L"StackPanel.Orientation", L"Horizontal"});
        styles.push_back({L"FrameworkElement.HorizontalAlignment", L"Center"});
    }
    return styles;
}

}

TrayLayout::TrayLayout(ElementRegistry& elements, std::function<void()> invalidate)
    : m_elements(elements), m_invalidate(std::move(invalidate)) {}

TrayLayout::~TrayLayout() {
    HRESULT hr = Restore();
    if (FAILED(hr))
        Log(L"Cannot restore tray layout", hr);
}

HRESULT TrayLayout::Bind(const Element& root) {
    ElementInfo info;
    HRESULT hr = root.Describe(info);
    bool grid = false;
    if (SUCCEEDED(hr))
        hr = GridLayout::Supports(root, grid);
    if (FAILED(hr))
        return hr;
    m_panel = grid ? Panel::Grid : Panel::Native;
    if (!grid && info.type == L"Windows.UI.Xaml.Controls.StackPanel")
        m_panel = Panel::Stack;
    diag::Write(diag::Level::Info, "dock.layout", Supported() ? "tray.compact" : "tray.native", {},
                info.type);
    return S_OK;
}

HRESULT TrayLayout::Apply(const Element& root, const TrayMetrics& metrics) {
    for (const auto& scale : m_retiredScales) {
        HRESULT hr = scale->Restore();
        if (FAILED(hr))
            return hr;
    }
    m_retiredScales.clear();
    HRESULT hr = m_properties.RestoreRetired();
    if (FAILED(hr))
        return LayoutError("tray.restore.properties", root, hr);
    if (m_panel == Panel::Grid) {
        hr = m_grid.Apply(root, {L"Auto"}, {L"*", std::to_wstring(metrics.clock)});
        if (FAILED(hr))
            return LayoutError("tray.rows", root, hr);
    }
    if (!m_visibility.property)
        hr = ParseSetter(L"UIElement.Visibility", L"Visible", false, m_visibility);
    if (FAILED(hr))
        return LayoutError("tray.parse.visibility", root, hr);
    for (const auto& element : m_elements.Find({L"", L"", root.Id()})) {
        ElementInfo info;
        element.Describe(info);
        auto styles = TrayStyles(m_elements, element, root.Id(), metrics, m_panel == Panel::Stack);
        for (const auto& rule : styles) {
            bool hold = rule.property == L"TextBlock.FontSize" ||
                        (rule.property == L"FrameworkElement.Width" && rule.value == L"Auto");
            hr = hold ? m_properties.HoldNumber(element, rule.property,
                                                rule.value == L"Auto"
                                                    ? std::numeric_limits<double>::quiet_NaN()
                                                    : std::stod(rule.value))
                      : m_properties.Ensure(element, rule.property, rule.value, rule.objectValue);
            if (FAILED(hr))
                return LayoutError("tray.property", element, hr, rule.property);
        }
        if (Glyph(info.type) && NativeContent(m_elements, info.parent)) {
            double height = metrics.height - 2 * metrics.verticalPadding - metrics.clock;
            hr = ScaleContent(element, std::clamp(height - 2 * metrics.iconPadding, 1.0, 16.0));
            if (FAILED(hr))
                return LayoutError("tray.glyph.scale", element, hr);
        }
    }
    return Arrange(root, metrics);
}

HRESULT TrayLayout::ScaleContent(const Element& element, double height) {
    auto found = m_scales.find(element.Id());
    if (found == m_scales.end()) {
        auto scale = std::make_unique<ContentScale>();
        HRESULT hr = scale->Attach(element, m_invalidate);
        if (FAILED(hr))
            return hr;
        found = m_scales.emplace(element.Id(), std::move(scale)).first;
    }
    return found->second->Apply(height);
}

HRESULT TrayLayout::Arrange(const Element& root, const TrayMetrics& metrics) {
    struct Item {
        Element element;
        double width;
        int order;
    };
    std::array<std::vector<Item>, 2> rows;
    std::array<double, 2> widths{};
    std::unordered_set<ElementId> active;
    for (const auto& element : m_elements.Children(root.Id())) {
        ElementInfo info;
        if (FAILED(element.Describe(info)))
            continue;
        if (info.name == L"ShowDesktopStack")
            continue;
        active.insert(element.Id());
        if (!m_observers.contains(element.Id())) {
            auto observer = std::make_unique<Observation>();
            HRESULT hr = observer->size.Attach(element, m_invalidate);
            if (FAILED(hr))
                return LayoutError("tray.item.observe.size", element, hr);
            hr = observer->visibility.Attach(element, m_visibility.property.Get(), m_invalidate);
            if (FAILED(hr))
                return LayoutError("tray.item.observe.visibility", element, hr);
            m_observers.emplace(element.Id(), std::move(observer));
        }
        double width = Width(element);
        bool weather = info.name == L"GlassDockbarWeather";
        unsigned row = weather || Clock(info.name) ? 1 : 0;
        rows[row].push_back({element, width, row ? (weather ? 0 : 1) : IconOrder(info.name)});
    }
    std::erase_if(m_observers, [&](const auto& entry) { return !active.contains(entry.first); });
    for (unsigned row = 0; row < rows.size(); ++row) {
        std::stable_sort(rows[row].begin(), rows[row].end(),
                         [](const auto& first, const auto& second) { return first.order < second.order; });
        for (const auto& item : rows[row]) {
            if (item.width > 0)
                widths[row] += item.width + (row && widths[row] > 0 ? metrics.footerGap : 0);
        }
    }
    double width = std::max(widths[0], widths[1]) + 2 * metrics.horizontalPadding;
    HRESULT hr = m_properties.Ensure(root, L"FrameworkElement.Width", std::to_wstring(width));
    if (FAILED(hr))
        return LayoutError("tray.width", root, hr);
    for (unsigned row = 0; row < rows.size(); ++row) {
        double x = 0;
        bool previous = false;
        for (const auto& item : rows[row]) {
            if (row && previous && item.width > 0)
                x += metrics.footerGap;
            auto margin = std::to_wstring(x) + L",0,0,0";
            if (m_panel == Panel::Stack) {
                double icons = metrics.height - 2 * metrics.verticalPadding - metrics.clock;
                margin = std::to_wstring(x) + L"," + std::to_wstring(row ? icons : 0) + L"," +
                         std::to_wstring(-x - item.width) + L"," + std::to_wstring(row ? 0 : metrics.clock);
            }
            hr = m_properties.Ensure(item.element, L"FrameworkElement.Margin", margin);
            if (FAILED(hr))
                return LayoutError("tray.item.place", item.element, hr);
            x += item.width;
            previous |= item.width > 0;
        }
    }
    return hr;
}

void TrayLayout::OnChanged(ElementChange change, const Element& element) {
    if (change != ElementChange::Added) {
        m_properties.Retire(element);
        auto found = m_scales.find(element.Id());
        if (found != m_scales.end()) {
            m_retiredScales.push_back(std::move(found->second));
            m_scales.erase(found);
        }
    }
}

HRESULT TrayLayout::Restore() {
    m_observers.clear();
    HRESULT result = S_OK;
    for (const auto& [id, scale] : m_scales) {
        HRESULT hr = scale->Restore();
        if (FAILED(hr))
            result = hr;
    }
    for (const auto& scale : m_retiredScales) {
        HRESULT hr = scale->Restore();
        if (FAILED(hr))
            result = hr;
    }
    if (FAILED(result))
        return result;
    m_scales.clear();
    m_retiredScales.clear();
    HRESULT hr = m_properties.RestoreAll();
    HRESULT grid = m_grid.Restore();
    return FAILED(hr) ? hr : grid;
}

}
