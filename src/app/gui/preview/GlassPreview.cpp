#include "controls/Control.h"
#include "GlassPreview.h"
#include "PreviewBackground.h"
#include "PreviewScene.h"
#include "PreviewWidgets.h"
#include <DockGeometry.h>
#include <cmath>

namespace glass::gui::preview {
using namespace controls;
namespace {
class GlassPreview final : public Control {
public:
    GlassPreview(HWND window, const SettingsTheme& theme) : Control(window, theme, true, false) {
        for (int channel = 2; channel <= 5; ++channel)
            motion[channel].To(1, FrameClock::Now(), 0);
    }
    PreviewStats Stats() const {
        return {status, material.RenderPasses()};
    }
    void RefreshBackground() {
        FinishTransition();
        background.Reload();
        material.InvalidateBackground();
        for (auto& snapshot : snapshots)
            snapshot.valid = false;
        Repaint();
    }
    void Update(const PreviewSettings& next) {
        if (settings == next)
            return;
        RECT bounds = Bounds();
        BOOL animations = TRUE;
        bool changedObject = settings.mode != next.mode ||
                             (next.mode == PreviewMode::Component && settings.component != next.component);
        bool animate = changedObject && settings.layout == next.layout && frameDC &&
                       EqualRect(&frameBounds, &bounds) && frameDpi == theme.Scale(96) &&
                       frameMonitor == MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) &&
                       IsWindowVisible(window) && !IsIconic(GetAncestor(window, GA_ROOT));
        if (animate) {
            SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
            animate = animations;
        }
        if (changedObject || settings.layout != next.layout)
            FinishTransition();
        if (animate) {
            previousDC = previous.Ensure(frameDC, bounds.right, bounds.bottom);
            if (previousDC)
                BitBlt(previousDC, 0, 0, bounds.right, bounds.bottom, frameDC, 0, 0, SRCCOPY);
        }
        settings = next;
        Animate(2, next.dock ? 1.f : 0.f, 210);
        Animate(3, next.shell ? 1.f : 0.f, 210);
        Animate(4, next.explorer ? 1.f : 0.f, 210);
        Animate(5, next.menus ? 1.f : 0.f, 210);
        if (animate && previousDC && SnapshotDC(frameDC)) {
            motion[1].To(0, FrameClock::Now(), 0);
            Animate(1, 1, 360);
        }
        Repaint();
    }

private:
    PreviewSettings settings;
    mutable PreviewBackground background;
    mutable PreviewMaterial material;
    mutable PaintBuffer dockBlend, frame;
    PaintBuffer previous;
    mutable HDC frameDC = nullptr;
    HDC previousDC = nullptr;
    mutable RECT frameBounds{};
    mutable int frameDpi = 0;
    mutable HMONITOR frameMonitor = nullptr;
    mutable HRESULT status = E_PENDING;
    mutable unsigned backgroundRevision = 0;
    mutable RECT windowBackground{};
    struct Snapshot {
        PaintBuffer pixels, backdrop;
        PreviewSettings settings;
        RECT bounds{};
        HMONITOR monitor = nullptr;
        int dpi = 0;
        std::array<float, 4> visibility{};
        bool valid = false;
    };
    mutable std::array<Snapshot, 2> snapshots;
    void FinishTransition() {
        previousDC = nullptr;
        motion[1].To(1, FrameClock::Now(), 0);
    }
    bool Message(UINT message, WPARAM wParam, LPARAM, LRESULT&) override {
        if (message == WM_THEMECHANGED) {
            FinishTransition();
            material.InvalidateBackground();
            for (auto& snapshot : snapshots)
                snapshot.valid = false;
        }
        if (message == WM_SIZE || message == WM_SETFONT || (message == WM_SHOWWINDOW && !wParam)) {
            FinishTransition();
            frameDC = nullptr;
        }
        return false;
    }
    HDC SnapshotDC(HDC dc) const {
        RECT bounds = Bounds();
        auto monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
        int dpi = theme.Scale(96);
        std::array<float, 4> visibility{motion[2].value, motion[3].value, motion[4].value, motion[5].value};
        auto& snapshot = snapshots[settings.layout];
        HDC cached = snapshot.pixels.Ensure(dc, bounds.right, bounds.bottom);
        HDC backdrop = snapshot.backdrop.Ensure(dc, bounds.right, bounds.bottom);
        if (!cached || !backdrop)
            return nullptr;
        if (!snapshot.valid || snapshot.settings != settings || !EqualRect(&snapshot.bounds, &bounds) ||
            snapshot.monitor != monitor || snapshot.dpi != dpi || snapshot.visibility != visibility) {
            PaintScene(cached, backdrop);
            snapshot.settings = settings;
            snapshot.bounds = bounds;
            snapshot.monitor = monitor;
            snapshot.dpi = dpi;
            snapshot.visibility = visibility;
            snapshot.valid = true;
        }
        return cached;
    }
    void Paint(HDC dc) const override {
        RECT bounds = Bounds();
        HDC cached = SnapshotDC(dc);
        frameDC = frame.Ensure(dc, bounds.right, bounds.bottom);
        if (!cached || !frameDC) {
            frameDC = nullptr;
            PaintScene(dc);
            return;
        }
        if (previousDC && motion[1].value < 1) {
            HDC backdrop = snapshots[settings.layout].backdrop.Ensure(dc, bounds.right, bounds.bottom);
            BitBlt(frameDC, 0, 0, bounds.right, bounds.bottom, backdrop, 0, 0, SRCCOPY);
            float progress = motion[1].value;
            bool outgoing = progress < .35f;
            float opacity = outgoing ? 1 - progress / .35f : (progress - .35f) / .65f;
            BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(255 * opacity)), 0};
            AlphaBlend(frameDC, 0, 0, bounds.right, bounds.bottom, outgoing ? previousDC : cached, 0, 0,
                       bounds.right, bounds.bottom, blend);
        } else
            BitBlt(frameDC, 0, 0, bounds.right, bounds.bottom, cached, 0, 0, SRCCOPY);
        BitBlt(dc, 0, 0, bounds.right, bounds.bottom, frameDC, 0, 0, SRCCOPY);
        frameBounds = bounds;
        frameDpi = theme.Scale(96);
        frameMonitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    }
    void PaintScene(HDC dc, HDC backdrop = nullptr) const {
        RECT bounds = Bounds();
        float dpi = theme.Scale(96) / 96.f;
        int width = static_cast<int>(std::lround(bounds.right / dpi));
        int height = static_cast<int>(std::lround(bounds.bottom / dpi));
        MONITORINFO monitor{sizeof(monitor), {}, {}, 0};
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
        double availableWidth =
            (monitor.rcMonitor.right - monitor.rcMonitor.left) * 96.0 / GetDpiForWindow(window);
        auto scene = MakePreviewScene(settings, width, height, dpi, availableWidth);
        auto dockPixel = [&](double value) {
            return static_cast<int>(std::lround(value * scene.scale * dpi));
        };
        auto rect = [&](float x, float y, float w, float h) {
            return RECT{LONG(std::lround(x * dpi)), LONG(std::lround(y * dpi)),
                        LONG(std::lround((x + w) * dpi)), LONG(std::lround((y + h) * dpi))};
        };
        SetDCBrushColor(dc, theme.Colors().Background);
        FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        background.Draw(window, dc, bounds, scene.scale * dpi * 96 / GetDpiForWindow(window));
        if (backdrop) {
            BitBlt(backdrop, 0, 0, bounds.right, bounds.bottom, dc, 0, 0, SRCCOPY);
            theme.MaskCorners(backdrop, bounds, theme.Scale(12), theme.Colors().Background);
        }
        auto drawWindow = [&] {
            SetDCBrushColor(dc, theme.Colors().Card);
            FillRect(dc, &scene.window, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            DrawPreviewWidget(dc, theme, scene.window, PreviewWidget::Window, 0);
        };
        if (!IsRectEmpty(&scene.window) && !scene.windowInFront)
            drawWindow();
        RECT composedWindow = scene.windowInFront ? RECT{} : scene.window;
        if (!EqualRect(&composedWindow, &windowBackground)) {
            material.InvalidateBackground();
            windowBackground = composedWindow;
        }
        if (backgroundRevision != background.Revision()) {
            backgroundRevision = background.Revision();
            material.InvalidateBackground();
        }
        status = material.Render(dc, bounds.right, bounds.bottom, scene.surfaces);
        auto surface = [&](int index, float glass) {
            const auto& region = scene.surfaces[index];
            if (glass < .999f || FAILED(status))
                theme.Round(dc, region.bounds, static_cast<int>(region.radius), theme.Colors().Card,
                            theme.Colors().Card);
            material.Draw(dc, index, glass);
        };
        {
            for (int index = 1; index <= 3; ++index) {
                if (IsRectEmpty(&scene.surfaces[index].bounds))
                    continue;
                auto component = scene.surfaces[index].style.component;
                int channel = component == GlassComponent::Explorer ? 4
                              : component == GlassComponent::Menu   ? 5
                              : component == GlassComponent::Tray   ? 2
                                                                    : 3;
                float glass = settings.mode == PreviewMode::Component ? 1 : motion[channel].value;
                surface(index, glass);
                DrawPreviewWidget(dc, theme, scene.surfaces[index].bounds, scene.widgets[index], glass);
            }
        }
        float visibility = settings.mode == PreviewMode::Component || settings.mode == PreviewMode::Fallback
                               ? 1
                               : motion[2].value;
        HDC blend =
            visibility > 0 && visibility < 1 ? dockBlend.Ensure(dc, bounds.right, bounds.bottom) : nullptr;
        if (blend)
            BitBlt(blend, 0, 0, bounds.right, bounds.bottom, dc, 0, 0, SRCCOPY);
        auto drawDock = [&](HDC dc, bool enabled) {
            if (!scene.showDock)
                return;
            RECT dock = scene.surfaces[0].bounds;
            RECT icons = scene.icons, tray = scene.tray;
            float contentScale = enabled ? scene.contentScale : 1;
            auto contentPixel = [&](double value) { return dockPixel(value * contentScale); };
            if (enabled) {
                if (FAILED(status))
                    theme.Round(dc, dock, static_cast<int>(scene.surfaces[0].radius), theme.Colors().Card,
                                theme.Colors().Border);
                else
                    material.Draw(dc, 0, 1);
            } else {
                RECT native = rect(0, height - 48 * scene.scale, width, 48 * scene.scale);
                theme.Round(dc, native, 0, theme.Colors().Field, theme.Colors().Border);
                dock = native;
                int left =
                    (bounds.right - dockPixel(PreviewAppWidth + DockSectionGap + PreviewTrayWidth)) / 2;
                icons = {left, native.top, left + dockPixel(PreviewAppWidth), native.bottom};
                left = icons.right + dockPixel(DockSectionGap);
                tray = {left, native.top, left + dockPixel(PreviewTrayWidth), native.bottom};
            }
            constexpr COLORREF colors[]{RGB(36, 166, 246), RGB(225, 233, 244), RGB(246, 188, 51),
                                        RGB(231, 100, 79), RGB(58, 171, 151),  RGB(109, 93, 220),
                                        RGB(73, 174, 232), RGB(92, 119, 210),  RGB(238, 132, 162)};
            for (int index = 0; index < PreviewIconCount; ++index) {
                int center = icons.left + contentPixel(index * 44 + 22);
                int x = center - contentPixel(24) / 2;
                int top = icons.bottom - contentPixel(36);
                RECT icon{x, top, x + contentPixel(24), top + contentPixel(24)};
                theme.Round(dc, icon, contentPixel(5), colors[index % 9], colors[index % 9]);
                RECT mark{x + contentPixel(5), top + contentPixel(7), x + contentPixel(19),
                          top + contentPixel(11)};
                theme.Round(dc, mark, theme.Scale(1), theme.Colors().Card, theme.Colors().Card);
            }
            RECT separator{tray.left - dockPixel(14), dock.top + dockPixel(8), tray.left - dockPixel(11),
                           dock.bottom - dockPixel(8)};
            theme.Round(dc, separator, theme.Scale(1), RGB(172, 196, 219), RGB(172, 196, 219));
            auto foreground = enabled ? RGB(240, 247, 255) : theme.Colors().Text;
            for (int index = 0; index < 5; ++index) {
                RECT icon{tray.left + contentPixel(4 + index * 26), tray.top + contentPixel(7),
                          tray.left + contentPixel(16 + index * 26), tray.top + contentPixel(19)};
                theme.Round(dc, icon, contentPixel(3), foreground, foreground);
            }
            for (int index = 0; index < 2; ++index) {
                RECT line{tray.left + contentPixel(4 + index * 62), tray.top + contentPixel(30),
                          tray.left + contentPixel(42 + index * 62), tray.top + contentPixel(34)};
                theme.Round(dc, line, contentPixel(2), foreground, foreground);
            }
        };
        drawDock(dc, visibility >= 1);
        if (blend) {
            drawDock(blend, true);
            BLENDFUNCTION opacity{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(255 * visibility)), 0};
            AlphaBlend(dc, 0, 0, bounds.right, bounds.bottom, blend, 0, 0, bounds.right, bounds.bottom,
                       opacity);
        }
        if (!IsRectEmpty(&scene.window) && scene.windowInFront)
            drawWindow();
        theme.MaskCorners(dc, bounds, theme.Scale(12), theme.Colors().Background);
    }
};
} // namespace
void AttachGlassPreview(HWND window, const SettingsTheme& theme) {
    new GlassPreview(window, theme);
}
void UpdateGlassPreview(HWND window, const PreviewSettings& settings) {
    static_cast<GlassPreview*>(Control::Find(window))->Update(settings);
}
void RefreshGlassPreview(HWND window) {
    static_cast<GlassPreview*>(Control::Find(window))->RefreshBackground();
}
PreviewStats GlassPreviewStats(HWND window) {
    return static_cast<GlassPreview*>(Control::Find(window))->Stats();
}
} // namespace glass::gui::preview
