//
//  OzzPlayer.cpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#include "OzzPlayer.hpp"
#include "ozz/base/maths/math_ex.h"
#include "ozz/base/maths/simd_math.h"
#include <iostream>
#include <cmath>

void OzzPlayer::init(const ozz::animation::Skeleton &skeleton) {
  _skeleton = &skeleton;

  int numSoaJoints = skeleton.num_soa_joints();
  int numJoints = skeleton.num_joints();

  _locals.resize(numSoaJoints);
  _models.resize(numJoints);
  _jointMatrices.resize(numJoints);
  _context.Resize(numJoints);
}

void OzzPlayer::play(const ozz::animation::Animation &animation, bool loop) {
  _animation = &animation;
  _loop = loop;
  _currentTime = 0.0f;
  _playing = true;
}

void OzzPlayer::update(float deltaTime) {
  if (!_playing || !_animation || !_skeleton) {
    return;
  }

  _currentTime += deltaTime;
  float duration = _animation->duration();

  if (_currentTime > duration) {
    if (_loop) {
      _currentTime = fmod(_currentTime, duration);
    } else {
      _currentTime = duration;
      _playing = false;
    }
  }

  // Sample animation
  ozz::animation::SamplingJob sampling;
  sampling.animation = _animation;
  sampling.context = &_context;
  sampling.ratio = _currentTime / duration;
  sampling.output = ozz::make_span(_locals);
  sampling.Run();

  // Local → Model space
  ozz::animation::LocalToModelJob ltm;
  ltm.skeleton = _skeleton;
  ltm.input = ozz::make_span(_locals);
  ltm.output = ozz::make_span(_models);
  ltm.Run();

  // Convert ozz matrices to simd_float4x4 using fast memcpy
  // ozz::math::Float4x4 and simd_float4x4 are both column-major and aligned
  static_assert(sizeof(ozz::math::Float4x4) == sizeof(simd_float4x4),
                "Matrix sizes must match for fast copy");
  
  std::memcpy(_jointMatrices.data(), _models.data(), 
              _skeleton->num_joints() * sizeof(simd_float4x4));
}
