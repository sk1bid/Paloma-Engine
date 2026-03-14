//
//  OzzLoader.hpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#pragma once
#include "ozz/animation/runtime/skeleton.h"
#include "ozz/animation/runtime/animation.h"
#include <string>

class OzzLoader {
public:
  static bool loadSkeleton(const std::string& path, ozz::animation::Skeleton& skeleton);
  static bool loadAnimation(const std::string& path, ozz::animation::Animation& animation);
};
