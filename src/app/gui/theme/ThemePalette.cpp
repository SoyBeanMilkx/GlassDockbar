#include "ThemePalette.h"
#include "cpp/cam/hct.h"
#include "cpp/cam/hct_solver.h"
#include "cpp/quantize/celebi.h"
#include "cpp/score/score.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace glass::gui {
namespace {
COLORREF Color(std::uint32_t argb) {
    return RGB((argb >> 16) & 255, (argb >> 8) & 255, argb & 255);
}
COLORREF Blend(COLORREF background, COLORREF foreground, double opacity) {
    auto mix = [opacity](int a, int b) { return std::lround(a + (b - a) * opacity); };
    return RGB(mix(GetRValue(background), GetRValue(foreground)),
               mix(GetGValue(background), GetGValue(foreground)),
               mix(GetBValue(background), GetBValue(foreground)));
}
}

ThemePalette ThemePalette::FromSeed(std::uint32_t seed) {
    using namespace material_color_utilities;
    ThemePalette colors;
    colors.seed = seed | 0xff000000;
    double hue = Hct(colors.seed).get_hue();
    auto tone = [hue](double chroma, double lightness) { return Color(SolveToInt(hue, chroma, lightness)); };
    colors.Background = tone(6, 98);
    colors.Sidebar = colors.Field = tone(6, 96);
    colors.Card = tone(6, 100);
    colors.Dialog = tone(6, 92);
    colors.Text = tone(6, 10);
    colors.Muted = tone(8, 30);
    colors.Border = tone(8, 80);
    colors.Outline = tone(8, 50);
    colors.Accent = colors.Success = tone(36, 40);
    colors.OnAccent = tone(36, 100);
    colors.Selected = tone(16, 90);
    colors.OnSelected = tone(16, 30);
    colors.Hover = tone(6, 92);
    colors.Track = tone(8, 90);
    colors.Disabled = Blend(colors.Background, colors.Text, .38);
    colors.DisabledContainer = Blend(colors.Background, colors.Text, .12);
    return colors;
}

ThemePalette ThemePalette::FromPixels(std::span<const std::uint32_t> pixels) {
    std::vector<std::uint32_t> samples;
    samples.reserve(std::min<size_t>(pixels.size(), 16384));
    size_t step = std::max<size_t>(1, (pixels.size() + 16383) / 16384);
    for (size_t i = 0; i < pixels.size(); i += step)
        if ((pixels[i] >> 24) == 255)
            samples.push_back(pixels[i]);
    if (samples.empty())
        return {};
    auto result = material_color_utilities::QuantizeCelebi(samples, 128);
    material_color_utilities::ScoreOptions options;
    options.desired = 1;
    options.fallback_color_argb = static_cast<int>(DefaultSeed);
    auto ranked = material_color_utilities::RankedSuggestions(result.color_to_count, options);
    return FromSeed(ranked.front());
}
}
