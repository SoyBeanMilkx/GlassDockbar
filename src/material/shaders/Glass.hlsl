// Ported from imgui-liquid-glass; original glass math (c) 2025 QmDeve, MIT.
#include "GlassMath.hlsli"

Texture2D backdrop : register(t0);
Texture2D regionBackdrop : register(t1);
Texture2D originalBackdrop : register(t2);
SamplerState linearClamp : register(s0);

cbuffer Parameters : register(b0) {
    float4 bounds;
    float4 radii;
    float4 refraction;
    float4 filterParams;
    float4 tint;
    float4 lighting;
    float4 light;
    float4 source;
    float4 blur;
    float4 blurBounds;
    float4 blurMask;
    float4 edgeFilter;
};

struct Vertex {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

Vertex Fullscreen(uint index : SV_VertexID) {
    Vertex value;
    value.uv = float2((index << 1) & 2, index & 2);
    value.position = float4(value.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return value;
}

float3 ToLinear(float3 color) {
    return float3(color.r <= 0.04045 ? color.r / 12.92 : pow((color.r + 0.055) / 1.055, 2.4),
                  color.g <= 0.04045 ? color.g / 12.92 : pow((color.g + 0.055) / 1.055, 2.4),
                  color.b <= 0.04045 ? color.b / 12.92 : pow((color.b + 0.055) / 1.055, 2.4));
}

float3 FromLinear(float3 color) {
    color = max(color, 0);
    return float3(color.r <= 0.0031308 ? color.r * 12.92 : 1.055 * pow(color.r, 1.0 / 2.4) - 0.055,
                  color.g <= 0.0031308 ? color.g * 12.92 : 1.055 * pow(color.g, 1.0 / 2.4) - 0.055,
                  color.b <= 0.0031308 ? color.b * 12.92 : 1.055 * pow(color.b, 1.0 / 2.4) - 0.055);
}

float2 BackdropUV(float2 pixel) {
    float2 uv = (pixel + bounds.xy - source.zw) / source.xy;
    float2 edge = 0.5 / source.xy;
    return clamp(uv, edge, 1 - edge);
}

float3 SampleContent(float2 pixel, float blend) {
    float2 uv = BackdropUV(pixel);
    float3 color = backdrop.Sample(linearClamp, uv).rgb;
    [branch] if (blend > 0) {
        color = lerp(color, regionBackdrop.Sample(linearClamp, uv).rgb, blend);
    }
    return color;
}

float4 Glass(Vertex input) : SV_TARGET {
    float2 pixel = input.uv * bounds.zw;
    float2 halfSize = bounds.zw * 0.5;
    float2 centered = pixel - halfSize;
    float radius = min(radiusAt(centered, radii), min(halfSize.x, halfSize.y));
    float distance = sdRoundedRect(centered, halfSize, radius);
    float smoothRadius = min(max(radius * 1.5, 30), min(halfSize.x, halfSize.y));
    float2 gradient = gradSdRoundedRect(centered, halfSize, smoothRadius);
    float2 derivative = gradSdRoundedRect(centered, halfSize, radius) * float2(ddx(pixel.x), ddy(pixel.y));
    float coverage = pixelCoverage(distance + edgeFilter.x, derivative * edgeFilter.y);
    if (coverage <= 0) {
        return edgeFilter.z > 0 ? float4(originalBackdrop.Sample(linearClamp, BackdropUV(pixel)).rgb, 1) : 0;
    }

    float shadeDistance = min(distance, -0.001);
    float2 outside = max(blurBounds.xy - pixel, pixel - (blurBounds.xy + blurBounds.zw));
    float blend = blurMask.y * (1 - smoothstep(-blurMask.x * 0.5, blurMask.x * 0.5, max(outside.x, outside.y)));
    float3 color;
    if (-shadeDistance >= refraction.x) {
        color = SampleContent(pixel, blend);
    } else {
        float depth = 1 - (-shadeDistance / refraction.x);
        float displacement = circleMap(depth) * refraction.y;
        float2 normal = safeNormalize(gradient + refraction.z * safeNormalize(centered, gradient), gradient);
        float2 refracted = pixel + displacement * normal;
        float intensity = refraction.w * centered.x * centered.y / max(halfSize.x * halfSize.y, 0.001);
        float2 spread = displacement * normal * intensity;
        float3 red = SampleContent(refracted + spread, blend);
        float3 orange = SampleContent(refracted + spread * (2.0 / 3.0), blend);
        float3 yellow = SampleContent(refracted + spread * (1.0 / 3.0), blend);
        float3 green = SampleContent(refracted, blend);
        float3 cyan = SampleContent(refracted - spread * (1.0 / 3.0), blend);
        float3 blue = SampleContent(refracted - spread * (2.0 / 3.0), blend);
        float3 purple = SampleContent(refracted - spread, blend);
        color.r = (red.r + orange.r + yellow.r) / 3.5 + purple.r / 7;
        color.g = orange.g / 7 + (yellow.g + green.g + cyan.g) / 3.5;
        color.b = (cyan.b + blue.b + purple.b) / 3;
    }

    float3 linearColor = ToLinear(saturate(color));
    float luminance = dot(linearColor, float3(0.2126, 0.7152, 0.0722));
    color = FromLinear(lerp(luminance.xxx, linearColor, filterParams.z));
    color = lerp(color, filterParams.y > 0 ? 1 : 0, abs(filterParams.y));
    color = (color - 0.5) * (1 + filterParams.x) + 0.5;
    color = lerp(color, tint.rgb, tint.a);
    color = applyGlassLighting(color, distance, gradient, refraction.x, derivative, lighting, light);
    if (edgeFilter.z > 0 && coverage < 1)
        return float4(lerp(originalBackdrop.Sample(linearClamp, BackdropUV(pixel)).rgb, saturate(color), coverage), 1);
    return float4(saturate(color) * coverage, coverage);
}

float4 Downsample(Vertex input) : SV_TARGET {
    float2 halfTexel = 0.5 / source.xy;
    return 0.25 * (backdrop.Sample(linearClamp, input.uv + halfTexel * float2(-1, -1)) +
                   backdrop.Sample(linearClamp, input.uv + halfTexel * float2(1, -1)) +
                   backdrop.Sample(linearClamp, input.uv + halfTexel * float2(-1, 1)) +
                   backdrop.Sample(linearClamp, input.uv + halfTexel));
}

float4 Blur(Vertex input) : SV_TARGET {
    float sigma = max(0.5, blur.z * 0.25);
    int support = min(96, (int)ceil(sigma * 3));
    float3 color = backdrop.Sample(linearClamp, input.uv).rgb;
    float normalization = 1;
    [loop] for (int tap = 1; tap <= support; tap += 2) {
        float a = exp(-0.5 * tap * tap / (sigma * sigma));
        float b = tap + 1 <= support ? exp(-0.5 * (tap + 1) * (tap + 1) / (sigma * sigma)) : 0;
        float weight = a + b;
        float offset = (tap * a + (tap + 1) * b) / weight;
        float2 delta = blur.xy * offset / source.xy;
        color += weight * (backdrop.Sample(linearClamp, input.uv + delta).rgb +
                           backdrop.Sample(linearClamp, input.uv - delta).rgb);
        normalization += 2 * weight;
    }
    return float4(color / normalization, 1);
}
