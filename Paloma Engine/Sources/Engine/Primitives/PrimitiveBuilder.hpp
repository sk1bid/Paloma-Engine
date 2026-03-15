#pragma once

#include <vector>
#include <simd/simd.h>

namespace Paloma {

/**
 * @brief Универсальная структура вершины для сгенерированных примитивов.
 */
struct PrimitiveVertex {
    simd_float3 position;
    simd_float3 normal;
    simd_float2 texCoord;
};

/**
 * @brief Данные сгенерированного меша (вершины и индексы).
 */
struct PrimitiveData {
    std::vector<PrimitiveVertex> vertices;
    std::vector<uint32_t> indices;
};

/**
 * @brief Статический класс для генерации базовых 3D фигур.
 */
class PrimitiveBuilder {
public:
    static PrimitiveData CreateCube(float width, float height, float length);
    static PrimitiveData CreatePlane(float width, float length, int resX = 1, int resZ = 1);
    static PrimitiveData CreateSphere(float radius, int sectors, int rings);
    /**
     * @brief Создает цилиндр или усеченный конус.
     * Если radiusBottom == radiusTop — обычный цилиндр.
     */
    static PrimitiveData CreateCylinderEx(float radiusBottom, float radiusTop, float height, int segments);
};

} // namespace Paloma
