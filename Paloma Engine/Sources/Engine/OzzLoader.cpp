//
//  OzzLoader.cpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#include "OzzLoader.hpp"
#include "ozz/base/io/archive.h"
#include "ozz/base/io/stream.h"

bool OzzLoader::loadSkeleton(const std::string &path,
                             ozz::animation::Skeleton &skeleton) {
  ozz::io::File file(path.c_str(), "rb");
  if (!file.opened())
    return false;

  ozz::io::IArchive archive(&file);
  if (!archive.TestTag<ozz::animation::Skeleton>())
    return false;

  archive >> skeleton;
  return true;
}

bool OzzLoader::loadAnimation(const std::string &path,
                              ozz::animation::Animation &animation) {
  ozz::io::File file(path.c_str(), "rb");
  if (!file.opened())
    return false;

  ozz::io::IArchive archive(&file);
  if (!archive.TestTag<ozz::animation::Animation>())
    return false;

  archive >> animation;
  return true;
}
