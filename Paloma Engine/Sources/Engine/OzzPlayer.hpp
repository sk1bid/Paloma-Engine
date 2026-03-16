//
//  OzzPlayer.hpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#pragma once

#include "ozz/animation/runtime/animation.h"
#include "ozz/animation/runtime/local_to_model_job.h"
#include "ozz/animation/runtime/sampling_job.h"
#include "ozz/animation/runtime/skeleton.h"
#include "ozz/base/containers/vector.h"
#include "ozz/base/maths/soa_transform.h"
#include "Handle.hpp"
#include <simd/simd.h>
#include <vector>

class OzzPlayer {
public:
  void init(Paloma::SkeletonHandle skeleton);
  void play(Paloma::AnimationHandle animation, bool loop = true);
  void update(float deltaTime);

  const std::vector<simd_float4x4> &getJointMatrices() const {
    return _jointMatrices;
  }
  int getJointCount() const { return _skeleton ? _skeleton->num_joints() : 0; }
  
  float getCurrentTime() const { return _currentTime; }
  float getDuration() const { return _animation ? _animation->duration() : 0.0f; }

private:
  Paloma::SkeletonHandle _skeletonHandle;
  Paloma::AnimationHandle _animationHandle;
  const ozz::animation::Skeleton *_skeleton = nullptr;
  const ozz::animation::Animation *_animation = nullptr;

  ozz::animation::SamplingJob::Context _context;
  ozz::vector<ozz::math::SoaTransform> _locals;
  ozz::vector<ozz::math::Float4x4> _models;

  std::vector<simd_float4x4> _jointMatrices;

  float _currentTime = 0.0f;
  bool _loop = true;
  bool _playing = false;
};
