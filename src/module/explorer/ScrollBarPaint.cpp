#include "ScrollBarPaint.h"
#include "UiMetrics.h"
#include <algorithm>
#include <cmath>
#include <uxtheme.h>
#include <vsstyle.h>

namespace glass::explorer {
namespace {
struct BufferedThread {
    HRESULT result = BufferedPaintInit();
    ~BufferedThread() {
        if (SUCCEEDED(result))
            BufferedPaintUnInit();
    }
};

float Segment(float x, float y, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float t = std::clamp(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
    return std::hypot(x - ax - dx * t, y - ay - dy * t);
}
}

bool PaintScrollBar(HDC dc, int part, int state, const RECT& rect, UINT dpi, bool dark) {
    UiTiming timing(UiWork::ScrollBar);
    bool thumb = part == SBP_THUMBBTNHORZ || part == SBP_THUMBBTNVERT;
    bool arrow = part == SBP_ARROWBTN;
    if (!thumb && !arrow) {
        if (part == SBP_GRIPPERHORZ || part == SBP_GRIPPERVERT)
            return true;
        if (part < SBP_LOWERTRACKHORZ || part > SBP_SIZEBOX)
            return false;
        return FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH))) != 0;
    }
    int direction = 0, interaction = state;
    if (arrow) {
        if (state >= ABS_UPNORMAL && state <= ABS_RIGHTDISABLED) {
            direction = (state - ABS_UPNORMAL) / 4;
            interaction = (state - ABS_UPNORMAL) % 4 + 1;
        } else if (state >= ABS_UPHOVER && state <= ABS_RIGHTHOVER) {
            direction = state - ABS_UPHOVER;
            interaction = SCRBS_HOVER;
        } else
            return false;
    }
    int width = rect.right - rect.left, height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0 || width > 16384 || height > 16384 || GetMapMode(dc) != MM_TEXT)
        return false;
    thread_local BufferedThread painting;
    if (FAILED(painting.result))
        return false;
    BP_PAINTPARAMS parameters{sizeof(parameters), BPPF_ERASE, nullptr, nullptr};
    HDC target = nullptr;
    HPAINTBUFFER buffer = BeginBufferedPaint(dc, &rect, BPBF_TOPDOWNDIB, &parameters, &target);
    if (!buffer)
        return false;
    RGBQUAD* pixels = nullptr;
    int stride = 0;
    if (FAILED(GetBufferedPaintBits(buffer, &pixels, &stride))) {
        EndBufferedPaint(buffer, FALSE);
        return false;
    }
    float scale = dpi / 96.0f;
    bool normal = interaction == SCRBS_NORMAL;
    float radius = (normal ? 1.5f : 2.5f) * scale;
    float alpha = interaction == SCRBS_DISABLED ? 70 : normal ? 150 : 210;
    BYTE color = dark ? 232 : 64;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float px = x + 0.5f - width * 0.5f, py = y + 0.5f - height * 0.5f;
            float distance;
            if (thumb) {
                bool horizontal = part == SBP_THUMBBTNHORZ;
                float along = horizontal ? px : py, across = horizontal ? py : px;
                float extent = std::max(0.0f, (horizontal ? width : height) * 0.5f - radius - scale);
                distance = std::hypot(std::max(std::abs(along) - extent, 0.0f), across) - radius;
            } else {
                float ax = direction < 2 ? px : py, ay = direction < 2 ? py : px;
                if (direction == 1 || direction == 3)
                    ay = -ay;
                float size = 3.0f * scale;
                distance = std::min(Segment(ax, ay, -size, size * 0.5f, 0, -size * 0.5f),
                                    Segment(ax, ay, 0, -size * 0.5f, size, size * 0.5f)) -
                           0.7f * scale;
            }
            BYTE a = static_cast<BYTE>(std::clamp(0.5f - distance, 0.0f, 1.0f) * alpha);
            BYTE value = static_cast<BYTE>(color * a / 255);
            pixels[y * stride + x] = {value, value, value, a};
        }
    }
    return SUCCEEDED(EndBufferedPaint(buffer, TRUE));
}
}
