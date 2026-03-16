//
//  Animation.hpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#pragma once

#include <string>
#include <vector>
#include <simd/simd.h>

enum class AnimationPath {
    Translation,
    Rotation,
    Scale,
    Weights
};

enum class AnimationInterpolation { Linear, Step, CubicSpline };

struct AnimationSampler {
  std::vector<float> inputTimes;
  std::vector<simd_float4> outputValues; // Используем float4 для выравнивания и кватернионов
  AnimationInterpolation interpolation = AnimationInterpolation::Linear;
};

#include <entt.hpp>

struct AnimationChannel {
  int samplerIndex = 0;
  int targetNodeIndex = -1;
  entt::entity targetEntity = entt::null;
  AnimationPath targetPath;
};

struct AnimationResource {
  std::string name;
  std::vector<AnimationSampler> samplers;
  std::vector<AnimationChannel> channels;
  float duration = 0.0f;
};
