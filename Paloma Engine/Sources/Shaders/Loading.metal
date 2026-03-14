#include <metal_stdlib>
using namespace metal;

struct VertexOut {
    float4 position [[position]];
    float2 uv;
};

struct LoadingConstants {
    float progress;
    float time;
    float2 resolution;
    float alpha; // Параметр для плавного растворения
};

vertex VertexOut loading_vertex(uint vid [[vertex_id]]) {
    VertexOut out;
    float2 grid = float2((vid << 1) & 2, vid & 2);
    out.position = float4(grid * 2.0f - 1.0f, 0.0f, 1.0f);
    out.uv = grid;
    return out;
}

fragment float4 loading_fragment(VertexOut in [[stage_in]],
                                constant LoadingConstants &constants [[buffer(0)]]) {
    float2 uv = in.uv;
    float aspect = constants.resolution.x / constants.resolution.y;
    float2 p = (uv - 0.5f) * 2.0f;
    p.x *= aspect;

    float dist = length(p);
    
    // Вычисляем точный радиус диагонали + 5% запаса
    float maxRadius = sqrt(1.0f + aspect * aspect) * 1.05f;
    
    // Ширина сглаживания в пикселях
    float pixelWidth = fwidth(dist);
    
    // Основной радиус (при 1.0 он касается углов)
    // Добавляем 2 пикселя запаса к maxRadius, чтобы точно не было черных дыр
    float currentRadius = constants.progress * (maxRadius + pixelWidth * 2.0f);
    
    float circle = 1.0f - smoothstep(currentRadius - pixelWidth, currentRadius + pixelWidth, dist);
    
    // Результирующий цвет: белый с учетом глобальной прозрачности перехода
    return float4(float3(1.0f), circle * constants.alpha);
}
