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

  // Convert ozz matrices to simd_float4x4
  for (int i = 0; i < (int)_skeleton->num_joints(); i++) {
    const ozz::math::Float4x4 &m = _models[i];

    alignas(16) float col0[4], col1[4], col2[4], col3[4];
    ozz::math::Store3PtrU(m.cols[0], col0);
    col0[3] = ozz::math::GetW(m.cols[0]);
    ozz::math::Store3PtrU(m.cols[1], col1);
    col1[3] = ozz::math::GetW(m.cols[1]);
    ozz::math::Store3PtrU(m.cols[2], col2);
    col2[3] = ozz::math::GetW(m.cols[2]);
    ozz::math::Store3PtrU(m.cols[3], col3);
    col3[3] = ozz::math::GetW(m.cols[3]);

    _jointMatrices[i] =
        simd_matrix(simd_make_float4(col0[0], col0[1], col0[2], col0[3]),
                    simd_make_float4(col1[0], col1[1], col1[2], col1[3]),
                    simd_make_float4(col2[0], col2[1], col2[2], col2[3]),
                    simd_make_float4(col3[0], col3[1], col3[2], col3[3]));
  }
}
