//
//  Skeleton.hpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#pragma once

#include <simd/simd.h>
#include <string>
#include <vector>

struct Joint {
  std::string name;
  int parentIndex = -1;
  simd_float4x4 inverseBindMatrix = matrix_identity_float4x4;
};

struct Skeleton {
  std::vector<Joint> joints;
  std::vector<simd_float4x4> jointMatrices; // Текущие матрицы для GPU
};
