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
  
  // TODO: [PHASE 2] Перенести освещение в ECS контекст
  std::vector<Light> lights;
  ImageBasedLight *pLightingEnvironment = nullptr;

  ImageBasedLight *getLightingEnvironment() const {
    return pLightingEnvironment;
  }

  static Scene *load(const std::string &path, MTL::Device *pDevice);
};
