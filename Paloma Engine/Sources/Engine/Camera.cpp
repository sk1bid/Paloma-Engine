//
//  Сamera.cpp
//  Paloma Engine
//
//  Created by Artem on 20.01.2026.
//

#include "Camera.hpp"

using namespace simd;

void PerspectiveCamera::setTransform(const matrix_float4x4 &transform) {
  // Извлечение позиции (последний столбец)
  this->position = transform.columns[3].xyz;

  // Извлечение ориентации (кватернион из вращения 3x3)
  matrix_float3x3 rotationMatrix;
  rotationMatrix.columns[0] = transform.columns[0].xyz;
  rotationMatrix.columns[1] = transform.columns[1].xyz;
  rotationMatrix.columns[2] = transform.columns[2].xyz;

  this->orientation = simd_quaternion(rotationMatrix);
}

matrix_float4x4 PerspectiveCamera::transform() const {
  // Создаем матрицу трансформации из позиции и ориентации

  // 1. Вращение из кватерниона
  matrix_float3x3 rot = simd_matrix3x3(this->orientation);

  // 2. Сборка матрицы 4x4
  matrix_float4x4 mat;
  mat.columns[0] = make_float4(rot.columns[0], 0.0f);
  mat.columns[1] = make_float4(rot.columns[1], 0.0f);
  mat.columns[2] = make_float4(rot.columns[2], 0.0f);
  mat.columns[3] = make_float4(this->position, 1.0f);

  return mat;
}

matrix_float4x4 PerspectiveCamera::viewMatrix() const {
  // View Matrix - это инвертированная матрица трансформации камеры.
  matrix_float4x4 tf = this->transform();
  return simd_inverse(tf);
}

matrix_float4x4 PerspectiveCamera::projectionMatrix(float aspectRatio) const {
  float fovRadians = this->fieldOfViewDegrees * (M_PI / 180.0f);
  return matrix_perspective_right_hand_reversed(fovRadians, aspectRatio, this->nearZ,
                                       this->farZ);
  }

  void PerspectiveCamera::getScreenToWorldRay(simd_float2 screenPos, simd_float2 screenSize, simd_float3& outOrigin, simd_float3& outDir) const {
    // 1. NDC (Normalized Device Coordinates) [-1, 1]
    float x = (2.0f * screenPos.x) / screenSize.x - 1.0f;
    float y = 1.0f - (2.0f * screenPos.y) / screenSize.y;

    // 2. Projection
    float aspect = screenSize.x / screenSize.y;
    matrix_float4x4 proj = projectionMatrix(aspect);
    matrix_float4x4 view = viewMatrix();
    matrix_float4x4 invVP = simd_inverse(simd_mul(proj, view));

    // Точка на ближней плоскости
    simd_float4 nearPointNDC = {x, y, 1.0f, 1.0f}; // Reversed-Z: 1.0 is near
    simd_float4 nearPointWorld4 = matrix_multiply(invVP, nearPointNDC);
    simd_float3 nearPointWorld = nearPointWorld4.xyz / nearPointWorld4.w;

    // Точка на дальней плоскости
    simd_float4 farPointNDC = {x, y, 0.0f, 1.0f}; // Reversed-Z: 0.0 is far
    simd_float4 farPointWorld4 = matrix_multiply(invVP, farPointNDC);
    simd_float3 farPointWorld = farPointWorld4.xyz / farPointWorld4.w;

    outOrigin = nearPointWorld;
    outDir = simd_normalize(farPointWorld - nearPointWorld);
  }
