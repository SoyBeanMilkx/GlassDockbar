Texture2D image : register(t0);
SamplerState samplerState : register(s0);
cbuffer Crop : register(b0) { float4 crop; };
struct Vertex { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };
Vertex VS(uint index : SV_VertexID) {
    Vertex v;
    v.uv = float2((index << 1) & 2, index & 2);
    v.position = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return v;
}
float4 PS(Vertex v) : SV_TARGET {
    return image.Sample(samplerState, clamp(v.uv * crop.xy, crop.zw, crop.xy - crop.zw));
}
