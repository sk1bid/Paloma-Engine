//
//  GLTFLoader.hpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#pragma once
#include <string>
#include <map>
#include <memory>
#include <simd/simd.h>
#include <Metal/Metal.hpp>
#include <MetalKit/MetalKit.hpp>
#include <entt.hpp>
#include "Handle.hpp"

class Scene;

class GLTFLoader {
public:
    static Scene* load(const std::string& path, MTL::Device* pDevice);
    static Paloma::MeshHandle loadInto(entt::registry& registry, const std::string& path, MTL::Device* pDevice, simd_float3 offset = {0,0,0}, simd_float3 scale = {1,1,1}, const std::string& namePrefix = "");
};
