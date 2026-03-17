#include <metal_stdlib>
using namespace metal;

struct DebugVertexIn {
    float3 position [[attribute(0)]];
    float4 color [[attribute(1)]];
};

struct DebugVertexOut {
    float4 position [[position]];
    float4 color;
};

struct FrameConstants {
    float4x4 viewMatrix;
    float4x4 projectionMatrix;
    float4x4 viewProjectionMatrix;
    // ... остальное нам здесь не нужно, главное совпадение макета памяти
};

vertex DebugVertexOut debug_vertex(
    uint vertexID [[vertex_id]],
    const device DebugVertexIn* vertices [[buffer(0)]],
    constant FrameConstants& frameConstants [[buffer(4)]]) 
{
    DebugVertexOut out;
    float4 worldPos = float4(vertices[vertexID].position, 1.0);
    out.position = frameConstants.viewProjectionMatrix * worldPos;
    out.color = vertices[vertexID].color;
    return out;
}

fragment float4 debug_fragment(DebugVertexOut in [[stage_in]]) {
    return in.color;
}