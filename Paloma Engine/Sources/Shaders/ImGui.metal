#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct ImGuiUniforms {
    float4x4 projectionMatrix;
};

struct VertexIn {
    float2 position  [[attribute(0)]];
    float2 texCoords [[attribute(1)]];
    uchar4 color     [[attribute(2)]];
};

struct VertexOut {
    float4 position [[position]];
    float2 texCoords;
    float4 color;
};

vertex VertexOut imgui_vertex_main(VertexIn in [[stage_in]],
                                  constant ImGuiUniforms &uniforms [[buffer(1)]]) {
    VertexOut out;
    out.position = uniforms.projectionMatrix * float4(in.position, 0, 1);
    out.texCoords = in.texCoords;
    out.color = float4(in.color) / 255.0;
    return out;
}

fragment half4 imgui_fragment_main(VertexOut in [[stage_in]],
                                   texture2d<half> fontTexture [[texture(0)]]) {
    constexpr sampler linearSampler(coord::normalized, min_filter::linear, mag_filter::linear);
    half4 texColor = fontTexture.sample(linearSampler, in.texCoords);
    return half4(in.color) * texColor;
}
