#include "Debug.hpp"
#include <cmath>

namespace Paloma {

std::vector<DebugVertex> Debug::_lines;

void Debug::DrawLine(simd_float3 start, simd_float3 end, simd_float4 color) {
    _lines.push_back({start, color});
    _lines.push_back({end, color});
}

void Debug::DrawBox(simd_float3 center, simd_float3 extents, simd_quatf rotation, simd_float4 color) {
    simd_float3 corners[8] = {
        { extents.x,  extents.y,  extents.z},
        {-extents.x,  extents.y,  extents.z},
        {-extents.x, -extents.y,  extents.z},
        { extents.x, -extents.y,  extents.z},
        { extents.x,  extents.y, -extents.z},
        {-extents.x,  extents.y, -extents.z},
        {-extents.x, -extents.y, -extents.z},
        { extents.x, -extents.y, -extents.z}
    };

    // Вращаем и смещаем точки
    for (int i = 0; i < 8; ++i) {
        corners[i] = simd_act(rotation, corners[i]) + center;
    }

    // Верхняя грань
    DrawLine(corners[0], corners[1], color);
    DrawLine(corners[1], corners[2], color);
    DrawLine(corners[2], corners[3], color);
    DrawLine(corners[3], corners[0], color);

    // Нижняя грань
    DrawLine(corners[4], corners[5], color);
    DrawLine(corners[5], corners[6], color);
    DrawLine(corners[6], corners[7], color);
    DrawLine(corners[7], corners[4], color);

    // Соединительные грани
    DrawLine(corners[0], corners[4], color);
    DrawLine(corners[1], corners[5], color);
    DrawLine(corners[2], corners[6], color);
    DrawLine(corners[3], corners[7], color);
}

void Debug::DrawSphere(simd_float3 center, float radius, simd_float4 color, int segments) {
    // Рисуем 3 пересекающихся круга по осям X, Y, Z
    float step = (2.0f * M_PI) / segments;
    
    for (int i = 0; i < segments; ++i) {
        float a1 = i * step;
        float a2 = (i + 1) * step;

        // Ось Y (горизонтальный круг)
        DrawLine({center.x + cosf(a1)*radius, center.y, center.z + sinf(a1)*radius},
                 {center.x + cosf(a2)*radius, center.y, center.z + sinf(a2)*radius}, color);

        // Ось X (вертикальный круг 1)
        DrawLine({center.x, center.y + cosf(a1)*radius, center.z + sinf(a1)*radius},
                 {center.x, center.y + cosf(a2)*radius, center.z + sinf(a2)*radius}, color);

        // Ось Z (вертикальный круг 2)
        DrawLine({center.x + cosf(a1)*radius, center.y + sinf(a1)*radius, center.z},
                 {center.x + cosf(a2)*radius, center.y + sinf(a2)*radius, center.z}, color);
    }
}

} // namespace Paloma