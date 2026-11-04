#include "WallpaperTheme.h"
#include <algorithm>
#include <shobjidl.h>
#include <vector>
#include <wincodec.h>
#include <wrl/client.h>

namespace glass::gui {
using Microsoft::WRL::ComPtr;
namespace {
struct Apartment {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Apartment() {
        if (SUCCEEDED(result))
            CoUninitialize();
    }
};
struct Wallpaper {
    std::filesystem::path path;
    COLORREF background = RGB(23, 107, 70);
};
Wallpaper CurrentWallpaper(RECT monitor) {
    Wallpaper source;
    ComPtr<IDesktopWallpaper> desktop;
    if (SUCCEEDED(CoCreateInstance(CLSID_DesktopWallpaper, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&desktop)))) {
        desktop->GetBackgroundColor(&source.background);
        UINT count = 0;
        desktop->GetMonitorDevicePathCount(&count);
        for (UINT i = 0; i < count; ++i) {
            wchar_t* device = nullptr;
            RECT area{};
            if (FAILED(desktop->GetMonitorDevicePathAt(i, &device)))
                continue;
            bool matches = SUCCEEDED(desktop->GetMonitorRECT(device, &area)) && EqualRect(&area, &monitor);
            if (matches) {
                wchar_t* path = nullptr;
                if (SUCCEEDED(desktop->GetWallpaper(device, &path)) && path)
                    source.path = path;
                CoTaskMemFree(path);
            }
            CoTaskMemFree(device);
            if (matches)
                return source;
        }
    }
    wchar_t path[32768]{};
    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, std::size(path), path, 0))
        source.path = path;
    return source;
}
}

ThemePalette PaletteFromWallpaper(const std::filesystem::path& path, COLORREF background) {
    if (path.empty()) {
        std::uint32_t pixel =
            0xff000000 | (GetRValue(background) << 16) | (GetGValue(background) << 8) | GetBValue(background);
        return ThemePalette::FromPixels({&pixel, 1});
    }
    Apartment apartment;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converter;
    UINT width = 0, height = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                  WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)) || !width || !height)
        return {};
    double scale = std::min(1., 128. / std::max(width, height));
    width = std::max(1u, static_cast<UINT>(width * scale));
    height = std::max(1u, static_cast<UINT>(height * scale));
    if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(frame.Get(), width, height, WICBitmapInterpolationModeFant)) ||
        FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                                     nullptr, 0, WICBitmapPaletteTypeCustom)))
        return {};
    std::vector<std::uint32_t> pixels(width * height);
    if (FAILED(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size() * 4),
                                     reinterpret_cast<BYTE*>(pixels.data()))))
        return {};
    for (auto& pixel : pixels) {
        unsigned alpha = pixel >> 24;
        auto blend = [alpha](unsigned color, unsigned background) {
            return (color * alpha + background * (255 - alpha) + 127) / 255;
        };
        pixel = 0xff000000 | (blend((pixel >> 16) & 255, GetRValue(background)) << 16) |
                (blend((pixel >> 8) & 255, GetGValue(background)) << 8) |
                blend(pixel & 255, GetBValue(background));
    }
    return ThemePalette::FromPixels(pixels);
}

WallpaperTheme::~WallpaperTheme() {
    {
        std::lock_guard lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_one();
    if (m_worker.joinable())
        m_worker.join();
}
void WallpaperTheme::Request(HWND window) {
    MONITORINFO monitor{sizeof(monitor), {}, {}, 0};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
    {
        std::lock_guard lock(m_mutex);
        m_window = window;
        m_monitor = monitor.rcMonitor;
        ++m_requested;
        m_result.reset();
    }
    if (!m_worker.joinable())
        m_worker = std::thread([this] { Work(); });
    m_wake.notify_one();
}
std::optional<ThemePalette> WallpaperTheme::Take() {
    std::lock_guard lock(m_mutex);
    auto result = std::move(m_result);
    m_result.reset();
    return result;
}
void WallpaperTheme::Work() {
    Apartment apartment;
    unsigned completed = 0;
    std::filesystem::path previousPath;
    std::filesystem::file_time_type previousTime{};
    COLORREF previousBackground = CLR_INVALID;
    ThemePalette cached;
    for (;;) {
        std::unique_lock lock(m_mutex);
        m_wake.wait(lock, [&] { return m_stop || completed != m_requested; });
        if (m_stop)
            return;
        auto generation = m_requested;
        auto window = m_window;
        auto monitor = m_monitor;
        lock.unlock();
        ThemePalette colors;
        try {
            auto source = CurrentWallpaper(monitor);
            std::error_code error;
            auto modified = source.path.empty() ? std::filesystem::file_time_type{}
                                                : std::filesystem::last_write_time(source.path, error);
            if (source.path != previousPath || modified != previousTime ||
                source.background != previousBackground) {
                cached = PaletteFromWallpaper(source.path, source.background);
                previousPath = source.path;
                previousTime = modified;
                previousBackground = source.background;
            }
            colors = cached;
        } catch (...) {
        }
        lock.lock();
        completed = generation;
        if (m_stop)
            return;
        if (generation == m_requested) {
            m_result = colors;
            PostMessageW(window, Changed, 0, 0);
        }
    }
}
}
