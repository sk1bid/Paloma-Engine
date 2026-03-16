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

namespace Paloma {
    struct ModelResource;
}

class GLTFLoader {
public:
    /**
     * @brief [НОВЫЙ] Загружает только данные модели в ResourceManager и структуру ModelResource.
     * Не создает никаких сущностей в ECS (Фаза 3).
     */
    static std::shared_ptr<Paloma::ModelResource> LoadModelData(const std::string& path, MTL::Device* pDevice);

    /**
     * @brief [УСТАРЕЛО] Загружает модель и тут же спавнит сущности. 
     * В будущем будет переписан через LoadModelData + World::Spawn.
     */
    static Paloma::MeshHandle loadInto(entt::registry& registry, const std::string& path, MTL::Device* pDevice, simd_float3 offset = {0,0,0}, simd_float3 scale = {1,1,1}, const std::string& namePrefix = "");
};

