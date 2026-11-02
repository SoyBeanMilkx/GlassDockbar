// Adapted from AndroidLiquidGlassView; (c) 2025 QmDeve, MIT.

float radiusAt(float2 position, float4 radii) {
    if (position.x >= 0.0)
        return position.y <= 0.0 ? radii.y : radii.z;
    return position.y <= 0.0 ? radii.x : radii.w;
}

float sdRoundedRect(float2 position, float2 halfSize, float radius) {
    float2 corner = abs(position) - (halfSize - radius);
    float outside = length(max(corner, float2(0.0, 0.0))) - radius;
    float inside = min(max(corner.x, corner.y), 0.0);
    return outside + inside;
}

// Pixel coverage integrates the edge over the pixel footprint.
float pixelCoverage(float signedDistance, float2 gradient) {
    float gradientLength = length(gradient);
    if (gradientLength < 1e-4)
        return signedDistance < 0.0 ? 1.0 : 0.0;
    float2 normal = abs(gradient) / gradientLength;
    float major = max(normal.x, normal.y);
    float minor = min(normal.x, normal.y);
    float offset = -signedDistance / gradientLength;
    float extent = 0.5 * (major + minor);
    if (offset <= -extent)
        return 0.0;
    if (offset >= extent)
        return 1.0;
    if (minor < 1e-4 || abs(offset) <= 0.5 * (major - minor))
        return clamp(0.5 + offset / major, 0.0, 1.0);
    float corner = extent - abs(offset);
    float area = corner * corner / (2.0 * major * minor);
    return offset < 0.0 ? area : 1.0 - area;
}

float safeSign(float value) {
    return value < 0.0 ? -1.0 : 1.0;
}

float2 safeNormalize(float2 value, float2 fallback) {
    float valueLength = length(value);
    return valueLength > 0.001 ? value / valueLength : fallback;
}

float2 gradSdRoundedRect(float2 position, float2 halfSize, float radius) {
    float2 corner = abs(position) - (halfSize - radius);
    if (corner.x >= 0.0 || corner.y >= 0.0) {
        float2 outside = max(corner, float2(0.0, 0.0));
        float outsideLength = length(outside);
        if (outsideLength > 0.001)
            return sign(position) * (outside / outsideLength);
        float useX = step(corner.y, corner.x);
        return float2(useX * safeSign(position.x), (1.0 - useX) * safeSign(position.y));
    }
    float useX = step(corner.y, corner.x);
    return sign(position) * float2(useX, 1.0 - useX);
}

float circleMap(float value) {
    float mapped = clamp(value, -1.0, 1.0);
    return 1.0 - sqrt(max(0.0, 1.0 - mapped * mapped));
}

float2 glassLightDirection(float4 light) {
    return safeNormalize(light.xy, float2(-0.7071, -0.7071));
}

// Antiderivative of pow(1 - sqrt(t / h), 5) with respect to t.
float rimIntegral(float t, float h) {
    float u = 1.0 - sqrt(clamp(t / h, 0.0, 1.0));
    float u6 = u * u * u * u * u * u;
    return 2.0 * h * u6 * (u / 7.0 - 1.0 / 6.0);
}

// Average the rim over the covered screen-space pixel footprint.
float filteredRim(float signedDistance, float edgeWidth, float2 distanceGradient) {
    float h = max(edgeWidth, 0.001);
    float halfPixelWidth = 0.5 * max(abs(distanceGradient.x) + abs(distanceGradient.y), 1e-4);
    float t0 = max(-signedDistance - halfPixelWidth, 0.0);
    float t1 = max(-signedDistance + halfPixelWidth, 0.0);
    if (t1 <= 0.0)
        return 0.0;
    if (t1 - t0 < 1e-4) {
        float u = 1.0 - sqrt(clamp(t0 / h, 0.0, 1.0));
        return u * u * u * u * u;
    }
    return (rimIntegral(t1, h) - rimIntegral(t0, h)) / (t1 - t0);
}

float3 applyGlassLighting(float3 color, float signedDistance, float2 normal, float edgeWidth,
                          float2 distanceGradient, float4 lighting, float4 light) {
    float rim = filteredRim(signedDistance, edgeWidth, distanceGradient);
    float2 lightDirection = glassLightDirection(light);

    float shadowFacing = max(dot(normal, -lightDirection), 0.0);
    color *= 1.0 - lighting.x * rim * shadowFacing;
    color += lighting.y * rim * (float3(1.0, 1.0, 1.0) - color);

    float specular = pow(max(dot(normal, lightDirection), 0.0), max(light.w, 1.0));
    color += lighting.z * rim * specular * (float3(1.0, 1.0, 1.0) - color);
    return color;
}
