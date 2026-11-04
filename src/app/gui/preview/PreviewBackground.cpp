#include "PreviewBackground.h"
#include <objidl.h>

#include <algorithm>
#include <gdiplus.h>

namespace glass::gui::preview {
PreviewBackground::PreviewBackground() {
    Reload();
}
PreviewBackground::~PreviewBackground() = default;

void PreviewBackground::Reload() {
    m_frame.reset();
    m_wallpaper.reset();
    wchar_t path[32768]{};
    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, std::size(path), path, 0) && *path) {
        auto image = std::make_unique<Gdiplus::Bitmap>(path);
        if (image->GetLastStatus() == Gdiplus::Ok && image->GetWidth() && image->GetHeight())
            m_wallpaper.reset(
                image->Clone(0, 0, image->GetWidth(), image->GetHeight(), PixelFormat32bppPARGB));
    }
}

bool PreviewBackground::Draw(HWND window, HDC target, RECT bounds, float sceneScale) {
    MONITORINFO monitor{sizeof(monitor), {}, {}, 0};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
    int width = bounds.right, height = bounds.bottom;
    if (!m_frame || m_frame->GetWidth() != static_cast<UINT>(width) ||
        m_frame->GetHeight() != static_cast<UINT>(height) || m_scale != sceneScale ||
        !EqualRect(&m_monitor, &monitor.rcMonitor)) {
        m_monitor = monitor.rcMonitor;
        m_scale = sceneScale;
        ++m_revision;
        m_frame = std::make_unique<Gdiplus::Bitmap>(width, height, PixelFormat32bppPARGB);
        Gdiplus::Graphics canvas(m_frame.get());
        canvas.Clear(Gdiplus::Color(255, 107, 152, 188));
        if (m_wallpaper) {
            float desktopWidth = std::max<LONG>(1, m_monitor.right - m_monitor.left) * sceneScale;
            float desktopHeight = std::max<LONG>(1, m_monitor.bottom - m_monitor.top) * sceneScale;
            float scale =
                std::max(desktopWidth / m_wallpaper->GetWidth(), desktopHeight / m_wallpaper->GetHeight());
            float w = m_wallpaper->GetWidth() * scale, h = m_wallpaper->GetHeight() * scale;
            // Show the same central bottom area that lies behind the real Dock, rather than a stretched
            // thumbnail.
            float x = (width - w) / 2, y = height - desktopHeight + (desktopHeight - h) / 2;
            canvas.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            canvas.DrawImage(m_wallpaper.get(), Gdiplus::RectF(x, y, w, h));
        }
    }
    Gdiplus::Graphics graphics(target);
    graphics.DrawImage(m_frame.get(), 0, 0, width, height);
    return m_wallpaper != nullptr;
}
} // namespace glass::gui::preview
