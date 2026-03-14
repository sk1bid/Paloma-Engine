//
//  Scene.hpp
//  Paloma Engine
//
//  Created by Artem on 20.01.2026.
//

#pragma once
#include "Animation.hpp"
#include "ShaderStructures.h"
#include "Skeleton.hpp"
#include "Components.hpp"
#include <Metal/Metal.hpp>
#include <entt.hpp>
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/animation/runtime/animation.h>
#include <ozz/base/memory/unique_ptr.h>
#include <memory>
#include <string>
#include <vector>

class ImageBasedLight;

class Scene {
public:
  entt::registry registry;
  entt::entity rootEntity = entt::null;
  entt::entity activeCamera = entt::null;

  std::vector<NS::SharedPtr<MTL::Resource>> resources;
  std::vector<Light> lights;
  ImageBasedLight *pLightingEnvironment = nullptr;

  std::vector<ozz::unique_ptr<ozz::animation::Skeleton>> ozzSkeletons;
  std::vector<ozz::unique_ptr<ozz::animation::Animation>> ozzAnimations;
  std::vector<AnimationResource> animations;

  const std::vector<NS::SharedPtr<MTL::Resource>> &getResources() const {
    return resources;
  }
  ImageBasedLight *getLightingEnvironment() const {
    return pLightingEnvironment;
  }

  static Scene *load(const std::string &path, MTL::Device *pDevice);
};
