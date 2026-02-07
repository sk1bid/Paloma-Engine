//
//  Animation.hpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#pragma once

#include <string>
#include <vector>

enum class AnimationInterpolation { Linear, Step, CubicSpline };

struct AnimationSampler {
  std::vector<float> inputTimes;
  std::vector<float> outputValues;
  AnimationInterpolation interpolation = AnimationInterpolation::Linear;
};

struct AnimationChannel {
  int samplerIndex = 0;
  int targetNode = -1;
  std::string targetPath; // "translation", "rotation", "scale", "weights"
};

struct AnimationClip {
  std::string name;
  std::vector<AnimationSampler> samplers;
  std::vector<AnimationChannel> channels;
  float duration = 0.0f;
};
