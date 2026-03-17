#pragma once
#include <simd/simd.h>
#include <vector>
#include "ShaderStructures.h"

namespace Paloma {

class Debug {
public:
    static void DrawLine(simd_float3 start, simd_float3 end, simd_float4 color);
    
    // Хелперы для коллайдеров
    static void DrawBox(simd_float3 center, simd_float3 extents, simd_quatf rotation, simd_float4 color);
    static void DrawSphere(simd_float3 center, float radius, simd_float4 color, int segments = 16);

    // Системные
    static const std::vector<DebugVertex>& GetLines() { return _lines; }
    static void Clear() { _lines.clear(); }

private:
    static std::vector<DebugVertex> _lines;
};

} // namespace Paloma