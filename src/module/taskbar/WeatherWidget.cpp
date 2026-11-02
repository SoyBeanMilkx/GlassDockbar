#include "WeatherWidget.h"
#include "module/xaml/Automation.h"
#include "module/xaml/XamlGeometry.h"
#include "utils/Logging.h"
#include <algorithm>
#include <cwctype>
#include <unordered_set>

namespace glass {
namespace {

std::wstring Temperature(std::wstring text) {
    std::erase_if(text, [](wchar_t value) { return std::iswspace(value); });
    bool number =
        std::any_of(text.begin(), text.end(), [](wchar_t value) { return value >= L'0' && value <= L'9'; });
    bool unit = text.find_first_of(L"\u00b0\u2103\u2109") != std::wstring::npos;
    return number && unit && text.size() <= 12 ? text : L"";
}

std::wstring WeatherGlyph(std::wstring description) {
    std::transform(description.begin(), description.end(), description.begin(), std::towlower);
    auto has = [&description](std::initializer_list<const wchar_t*> words) {
        return std::any_of(words.begin(), words.end(), [&description](const auto* word) {
            return description.find(word) != std::wstring::npos;
        });
    };
    if (has({L"\u96f7", L"thunder", L"storm"})) {
        return L"\u26a1";
    }
    if (has({L"\u96ea", L"snow", L"sleet"})) {
        return L"\u2744";
    }
    if (has({L"\u96e8", L"rain", L"drizzle", L"shower"})) {
        return L"\u2614";
    }
    if (has({L"\u96fe", L"\u973e", L"fog", L"haze", L"mist"})) {
        return L"\u224b";
    }
    if (has({L"\u6674", L"sun", L"clear"})) {
        return has({L"\u4e91", L"cloud"}) ? L"\u26c5" : L"\u2600";
    }
    return L"\u2601";
}

HRESULT Set(IInspectable* object, const std::wstring& property, const std::wstring& value) {
    PropertyValue parsed;
    HRESULT hr = ParseSetter(property, value, false, parsed);
    ComPtr<xaml::IDependencyObject> target;
    if (SUCCEEDED(hr)) {
        hr =
            object->QueryInterface(xaml::DependencyObjectId, reinterpret_cast<void**>(target.GetAddressOf()));
    }
    return FAILED(hr) ? hr : target->SetValue(parsed.property.Get(), parsed.value.Get());
}

double VisibilityScore(const ElementRegistry& elements, const Element& element, ElementId root) {
    double score = 1;
    Element current = element;
    for (unsigned depth = 0; current.Id() && current.Id() != root && depth < 24; ++depth) {
        ComPtr<xaml::IUIElement> object;
        if (SUCCEEDED(current.Resolve(xaml::UIElementId, reinterpret_cast<void**>(object.GetAddressOf())))) {
            double opacity = 1;
            int visibility = 0;
            object->get_Opacity(&opacity);
            object->get_Visibility(&visibility);
            score *= visibility ? 0 : opacity;
        }
        ElementInfo info;
        if (FAILED(current.Describe(info))) {
            break;
        }
        current = elements.Get(info.parent);
    }
    return score;
}

}

WeatherWidget::WeatherWidget(ElementRegistry& elements, std::function<void()> invalidate)
    : m_elements(elements), m_invalidate(std::move(invalidate)) {}

WeatherWidget::~WeatherWidget() {
    Restore();
}

std::wstring WeatherWidget::Text(const Element& element) const {
    ComPtr<IInspectable> value;
    std::wstring text;
    if (SUCCEEDED(element.Read(m_textProperty.property.Get(), value))) {
        StringValue(value.Get(), text);
    }
    return text;
}

void WeatherWidget::OnProperty(const Element& element) {
    ElementInfo info;
    if (SUCCEEDED(element.Describe(info)) && info.type == L"Windows.UI.Xaml.Controls.TextBlock") {
        for (const auto& candidate : m_elements.Children(info.parent)) {
            if (!Temperature(Text(candidate)).empty()) {
                m_preferred = candidate.Id();
            }
        }
    }
    if (m_invalidate) {
        m_invalidate();
    }
}

HRESULT WeatherWidget::Observe() {
    std::unordered_set<ElementId> active;
    ElementQuery query;
    query.ancestor = m_source.Id();
    for (const auto& element : m_elements.Find(query)) {
        ElementInfo info;
        element.Describe(info);
        auto* property = element.Id() == m_source.Id() ? m_visibilityProperty.property.Get()
                         : info.type == L"Windows.UI.Xaml.Controls.TextBlock" ? m_textProperty.property.Get()
                                                                              : nullptr;
        if (!property) {
            continue;
        }
        active.insert(element.Id());
        if (m_observers.contains(element.Id())) {
            continue;
        }
        auto observer = std::make_unique<PropertyObserver>();
        HRESULT hr = observer->Attach(element, property, [this, element] { OnProperty(element); });
        if (FAILED(hr)) {
            return hr;
        }
        m_observers.emplace(element.Id(), std::move(observer));
    }
    std::erase_if(m_observers, [&active](const auto& entry) { return !active.contains(entry.first); });
    return S_OK;
}

HRESULT WeatherWidget::Create(const Element& parent, double height) {
    auto markup =
        L"<Button xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\" Name=\"GlassDockbarWeather\" "
        L"AutomationProperties.AutomationId=\"GlassDockbarWeather\" Grid.Row=\"1\" Grid.Column=\"0\" "
        L"HorizontalAlignment=\"Left\" VerticalAlignment=\"Center\" "
        L"MinWidth=\"56\" MaxWidth=\"80\" MinHeight=\"0\" Height=\"" +
        std::to_wstring(height) +
        L"\" Padding=\"6,0\" BorderThickness=\"0\" CornerRadius=\"8\" Background=\"Transparent\" "
        L"Foreground=\"{ThemeResource SystemControlForegroundBaseHighBrush}\"><Button.Resources>"
        L"<SolidColorBrush x:Key=\"ButtonBackgroundPointerOver\" "
        L"Color=\"#18FFFFFF\"/>"
        L"<SolidColorBrush x:Key=\"ButtonBackgroundPressed\" "
        L"Color=\"#28FFFFFF\"/>"
        L"<SolidColorBrush x:Key=\"ButtonForegroundPointerOver\" Color=\"{ThemeResource "
        L"SystemBaseHighColor}\"/>"
        L"<SolidColorBrush x:Key=\"ButtonForegroundPressed\" Color=\"{ThemeResource SystemBaseHighColor}\"/>"
        L"</Button.Resources><StackPanel Orientation=\"Horizontal\" VerticalAlignment=\"Center\">"
        L"<TextBlock Name=\"GlassDockbarWeatherIcon\" FontFamily=\"Segoe UI Symbol\" FontSize=\"15\" "
        L"Width=\"16\" TextAlignment=\"Center\" VerticalAlignment=\"Center\" Text=\"\u2601\"/>"
        L"<TextBlock Name=\"GlassDockbarWeatherTemperature\" FontSize=\"12\" FontWeight=\"SemiBold\" "
        L"Margin=\"3,0,0,0\" VerticalAlignment=\"Center\" Text=\"--\"/>"
        L"</StackPanel></Button>";
    PropertyValue parsed, content;
    HRESULT hr = ParseSetter(L"FrameworkElement.Tag", markup, true, parsed);
    if (SUCCEEDED(hr)) {
        hr = ParseSetter(L"ContentControl.Content", L"", false, content);
    }
    ComPtr<xaml::IDependencyObject> button;
    if (SUCCEEDED(hr)) {
        hr = parsed.value->QueryInterface(xaml::DependencyObjectId,
                                          reinterpret_cast<void**>(button.GetAddressOf()));
    }
    ComPtr<IInspectable> panel;
    if (SUCCEEDED(hr)) {
        hr = button->GetValue(content.property.Get(), panel.GetAddressOf());
    }
    ComPtr<xaml::IElementVector> children;
    if (SUCCEEDED(hr)) {
        hr = ChildrenOf(panel.Get(), children);
    }
    if (SUCCEEDED(hr)) {
        hr = children->GetAt(0, m_glyph.GetAddressOf());
    }
    if (SUCCEEDED(hr)) {
        hr = children->GetAt(1, m_text.GetAddressOf());
    }
    if (SUCCEEDED(hr)) {
        hr = m_click.Attach(parsed.value.Get(), [this] {
            HRESULT hr = ActivateElement(m_source);
            Log(L"Native widgets activation; source=" + std::to_wstring(m_source.Id()) + L" tick=" +
                    std::to_wstring(GetTickCount64()),
                hr);
            return S_OK;
        });
    }
    if (SUCCEEDED(hr)) {
        hr = m_button.Attach(parent, parsed.value.Get());
    }
    return hr;
}

HRESULT WeatherWidget::Refresh() {
    Element selected;
    double best = -1;
    ElementQuery query;
    query.ancestor = m_source.Id();
    query.type = L"Windows.UI.Xaml.Controls.TextBlock";
    for (const auto& element : m_elements.Find(query)) {
        if (Temperature(Text(element)).empty()) {
            continue;
        }
        double score = element.Id() == m_preferred ? 2 : VisibilityScore(m_elements, element, m_source.Id());
        if (score >= best) {
            best = score;
            selected = element;
        }
    }
    auto temperature = selected.Id() ? Temperature(Text(selected)) : m_temperature;
    std::wstring description = m_description;
    ElementInfo info;
    if (SUCCEEDED(selected.Describe(info))) {
        for (const auto& sibling : m_elements.Children(info.parent)) {
            auto text = Text(sibling);
            if (!text.empty() && text.size() <= 40 && Temperature(text).empty()) {
                description = std::move(text);
            }
        }
    }
    if (temperature.empty()) {
        temperature = L"--";
    }
    if (temperature == m_temperature && description == m_description) {
        return S_OK;
    }
    auto label = L"\u5929\u6c14 " + temperature + (description.empty() ? L"" : L" " + description);
    HRESULT hr = Set(m_text.Get(), L"TextBlock.Text", temperature);
    if (SUCCEEDED(hr)) {
        hr = Set(m_glyph.Get(), L"TextBlock.Text", WeatherGlyph(description));
    }
    if (SUCCEEDED(hr)) {
        hr = Set(m_button.Object(), L"AutomationProperties.Name", label);
    }
    if (SUCCEEDED(hr)) {
        hr = Set(m_button.Object(), L"ToolTipService.ToolTip", label);
    }
    if (SUCCEEDED(hr)) {
        m_temperature = std::move(temperature);
        m_description = std::move(description);
    }
    return hr;
}

HRESULT WeatherWidget::Apply(const Element& frame, const Element& trayRoot, double height) {
    HRESULT hr = m_properties.RestoreRetired();
    if (FAILED(hr)) {
        return hr;
    }
    ElementQuery query;
    query.ancestor = frame.Id();
    query.type = L"Taskbar.AugmentedEntryPointButton";
    auto sources = m_elements.Find(query);
    if (sources.empty()) {
        hr = Restore();
        return FAILED(hr) ? hr : S_FALSE;
    }
    if (m_source.Id() != sources.front().Id()) {
        hr = Restore();
        if (FAILED(hr)) {
            return hr;
        }
        m_source = sources.front();
        hr = ParseSetter(L"TextBlock.Text", L"", false, m_textProperty);
        if (SUCCEEDED(hr)) {
            hr = ParseSetter(L"UIElement.Visibility", L"Visible", false, m_visibilityProperty);
        }
        if (SUCCEEDED(hr)) {
            ComPtr<IInspectable> action;
            hr = GetActivationProvider(m_source, action);
        }
        if (FAILED(hr)) {
            Log(L"Cannot access native weather", hr);
            return hr;
        }
    }
    if (!m_button.Object()) {
        hr = Create(trayRoot, height);
    }
    if (SUCCEEDED(hr)) {
        hr = Observe();
    }
    if (SUCCEEDED(hr)) {
        hr = Refresh();
    }
    // Keep the native action loaded while removing its visual and layout footprint.
    for (const auto& [property, value] :
         {std::pair{L"FrameworkElement.MinWidth", L"0"}, std::pair{L"FrameworkElement.Width", L"0"},
          std::pair{L"FrameworkElement.MaxWidth", L"0"}, std::pair{L"FrameworkElement.Margin", L"0"},
          std::pair{L"UIElement.Opacity", L"0"}, std::pair{L"UIElement.IsHitTestVisible", L"False"},
          std::pair{L"Control.IsTabStop", L"False"}}) {
        if (SUCCEEDED(hr)) {
            hr = m_properties.Ensure(m_source, property, value);
        }
    }
    return FAILED(hr) ? hr : m_button.Ensure();
}

void WeatherWidget::OnChanged(ElementChange change, const Element& element) {
    if (change != ElementChange::Added) {
        m_properties.Retire(element);
    }
}

HRESULT WeatherWidget::Restore() {
    m_click.Reset();
    m_observers.clear();
    HRESULT hr = m_button.Reset();
    HRESULT restored = m_properties.RestoreAll();
    if (FAILED(restored)) {
        hr = restored;
    }
    m_glyph.Reset();
    m_text.Reset();
    m_source = {};
    m_preferred = 0;
    m_temperature.clear();
    m_description.clear();
    return hr;
}

}
