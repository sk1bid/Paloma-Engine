#include "PrimitiveBuilder.hpp"
#include <cmath>

namespace Paloma {

PrimitiveData PrimitiveBuilder::CreateCube(float width, float height, float length) {
    PrimitiveData data;
    
    float w2 = width / 2.0f;
    float h2 = height / 2.0f;
    float l2 = length / 2.0f;

    // 24 вершины (по 4 на каждую из 6 граней) для независимых нормалей и UV
    data.vertices = {
        // Front face (+Z)
        {{-w2, -h2,  l2}, {0, 0, 1}, {0, 1}},
        {{ w2, -h2,  l2}, {0, 0, 1}, {1, 1}},
        {{ w2,  h2,  l2}, {0, 0, 1}, {1, 0}},
        {{-w2,  h2,  l2}, {0, 0, 1}, {0, 0}},
        
        // Back face (-Z)
        {{ w2, -h2, -l2}, {0, 0, -1}, {0, 1}},
        {{-w2, -h2, -l2}, {0, 0, -1}, {1, 1}},
        {{-w2,  h2, -l2}, {0, 0, -1}, {1, 0}},
        {{ w2,  h2, -l2}, {0, 0, -1}, {0, 0}},
        
        // Top face (+Y)
        {{-w2,  h2,  l2}, {0, 1, 0}, {0, 1}},
        {{ w2,  h2,  l2}, {0, 1, 0}, {1, 1}},
        {{ w2,  h2, -l2}, {0, 1, 0}, {1, 0}},
        {{-w2,  h2, -l2}, {0, 1, 0}, {0, 0}},
        
        // Bottom face (-Y)
        {{-w2, -h2, -l2}, {0, -1, 0}, {0, 1}},
        {{ w2, -h2, -l2}, {0, -1, 0}, {1, 1}},
        {{ w2, -h2,  l2}, {0, -1, 0}, {1, 0}},
        {{-w2, -h2,  l2}, {0, -1, 0}, {0, 0}},
        
        // Right face (+X)
        {{ w2, -h2,  l2}, {1, 0, 0}, {0, 1}},
        {{ w2, -h2, -l2}, {1, 0, 0}, {1, 1}},
        {{ w2,  h2, -l2}, {1, 0, 0}, {1, 0}},
        {{ w2,  h2,  l2}, {1, 0, 0}, {0, 0}},
        
        // Left face (-X)
        {{-w2, -h2, -l2}, {-1, 0, 0}, {0, 1}},
        {{-w2, -h2,  l2}, {-1, 0, 0}, {1, 1}},
        {{-w2,  h2,  l2}, {-1, 0, 0}, {1, 0}},
        {{-w2,  h2, -l2}, {-1, 0, 0}, {0, 0}}
    };

    // 36 индексов (6 граней * 2 треугольника * 3 вершины)
    // Порядок обхода Counter-Clockwise (CCW)
    for (uint32_t i = 0; i < 6; ++i) {
        uint32_t v0 = i * 4;
        data.indices.push_back(v0);
        data.indices.push_back(v0 + 1);
        data.indices.push_back(v0 + 2);
        
        data.indices.push_back(v0);
        data.indices.push_back(v0 + 2);
        data.indices.push_back(v0 + 3);
    }

    return data;
}

PrimitiveData PrimitiveBuilder::CreatePlane(float width, float length, int resX, int resZ) {
    PrimitiveData data;
    
    int vCount = (resX + 1) * (resZ + 1);
    data.vertices.reserve(vCount);
    data.indices.reserve(resX * resZ * 6);
    
    float halfW = width / 2.0f;
    float halfL = length / 2.0f;
    float dx = width / resX;
    float dz = length / resZ;
    float du = 1.0f / resX;
    float dv = 1.0f / resZ;

    // Вершины
    for (int i = 0; i <= resZ; ++i) {
        float z = halfL - i * dz;
        for (int j = 0; j <= resX; ++j) {
            float x = -halfW + j * dx;
            PrimitiveVertex v;
            v.position = {x, 0.0f, z};
            v.normal = {0.0f, 1.0f, 0.0f}; // Вверх
            v.texCoord = {j * du, i * dv};
            data.vertices.push_back(v);
        }
    }

    // Индексы
    for (int i = 0; i < resZ; ++i) {
        for (int j = 0; j < resX; ++j) {
            uint32_t v0 = i * (resX + 1) + j;
            uint32_t v1 = v0 + 1;
            uint32_t v2 = (i + 1) * (resX + 1) + j;
            uint32_t v3 = v2 + 1;

            data.indices.push_back(v0);
            data.indices.push_back(v2);
            data.indices.push_back(v1);

            data.indices.push_back(v1);
            data.indices.push_back(v2);
            data.indices.push_back(v3);
        }
    }
    
    return data;
}

PrimitiveData PrimitiveBuilder::CreateSphere(float radius, int sectors, int rings) {
    PrimitiveData data;
    
    float const R = 1.0f / (float)(rings - 1);
    float const S = 1.0f / (float)(sectors - 1);
    int r, s;

    data.vertices.resize(rings * sectors);
    data.indices.resize(rings * sectors * 6);
    
    auto v_ptr = data.vertices.begin();
    for(r = 0; r < rings; r++) for(s = 0; s < sectors; s++) {
        float const y = sin( -M_PI_2 + M_PI * r * R );
        float const x = cos(2*M_PI * s * S) * sin( M_PI * r * R );
        float const z = sin(2*M_PI * s * S) * sin( M_PI * r * R );

        v_ptr->texCoord = {s*S, r*R};
        v_ptr->position = {x * radius, y * radius, z * radius};
        v_ptr->normal = {x, y, z}; // Нормаль для сферы совпадает с направлением
        v_ptr++;
    }

    auto i_ptr = data.indices.begin();
    for(r = 0; r < rings - 1; r++) for(s = 0; s < sectors - 1; s++) {
        *i_ptr++ = r * sectors + s;
        *i_ptr++ = r * sectors + (s+1);
        *i_ptr++ = (r+1) * sectors + (s+1);

        *i_ptr++ = r * sectors + s;
        *i_ptr++ = (r+1) * sectors + (s+1);
        *i_ptr++ = (r+1) * sectors + s;
    }
    
    // Обрезаем пустые элементы в конце вектора индексов
    data.indices.resize(std::distance(data.indices.begin(), i_ptr));

    return data;
}

PrimitiveData PrimitiveBuilder::CreateCylinderEx(float radiusBottom, float radiusTop, float height, int segments) {
    PrimitiveData data;
    
    float h2 = height / 2.0f;
    float angleStep = (2.0f * M_PI) / (float)segments;

    // --- 1. БОКОВАЯ ПОВЕРХНОСТЬ ---
    // Нам нужны независимые вершины сверху и снизу для правильных нормалей
    for (int i = 0; i <= segments; ++i) {
        float angle = i * angleStep;
        float cosA = cos(angle);
        float sinA = sin(angle);

        // Угол наклона нормали для усеченного конуса
        float slope = (radiusBottom - radiusTop) / height;
        simd_float3 normal = simd_normalize((simd_float3){cosA, slope, sinA});

        // Нижняя вершина
        data.vertices.push_back({
            {radiusBottom * cosA, -h2, radiusBottom * sinA},
            normal,
            {(float)i / segments, 1.0f}
        });
        // Верхняя вершина
        data.vertices.push_back({
            {radiusTop * cosA, h2, radiusTop * sinA},
            normal,
            {(float)i / segments, 0.0f}
        });
    }

    for (int i = 0; i < segments; ++i) {
        uint32_t v0 = i * 2;
        uint32_t v1 = v0 + 1;
        uint32_t v2 = v0 + 2;
        uint32_t v3 = v0 + 3;

        data.indices.push_back(v0);
        data.indices.push_back(v2);
        data.indices.push_back(v1);

        data.indices.push_back(v1);
        data.indices.push_back(v2);
        data.indices.push_back(v3);
    }

    // --- 2. НИЖНЯЯ КРЫШКА ---
    uint32_t bottomCenterIdx = (uint32_t)data.vertices.size();
    data.vertices.push_back({{0, -h2, 0}, {0, -1, 0}, {0.5f, 0.5f}});
    
    for (int i = 0; i <= segments; ++i) {
        float angle = i * angleStep;
        data.vertices.push_back({
            {radiusBottom * cos(angle), -h2, radiusBottom * sin(angle)},
            {0, -1, 0},
            {0.5f + 0.5f * cos(angle), 0.5f + 0.5f * sin(angle)}
        });
    }
    
    for (int i = 0; i < segments; ++i) {
        data.indices.push_back(bottomCenterIdx);
        data.indices.push_back(bottomCenterIdx + i + 1);
        data.indices.push_back(bottomCenterIdx + i + 2);
    }

    // --- 3. ВЕРХНЯЯ КРЫШКА ---
    uint32_t topCenterIdx = (uint32_t)data.vertices.size();
    data.vertices.push_back({{0, h2, 0}, {0, 1, 0}, {0.5f, 0.5f}});
    
    for (int i = 0; i <= segments; ++i) {
        float angle = i * angleStep;
        data.vertices.push_back({
            {radiusTop * cos(angle), h2, radiusTop * sin(angle)},
            {0, 1, 0},
            {0.5f + 0.5f * cos(angle), 0.5f + 0.5f * sin(angle)}
        });
    }
    
    for (int i = 0; i < segments; ++i) {
        data.indices.push_back(topCenterIdx);
        data.indices.push_back(topCenterIdx + i + 2);
        data.indices.push_back(topCenterIdx + i + 1);
    }

    return data;
}

} // namespace Paloma
