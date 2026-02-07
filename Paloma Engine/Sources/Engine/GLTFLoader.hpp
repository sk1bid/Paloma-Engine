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
#include <Metal/Metal.hpp>
#include <MetalKit/MetalKit.hpp>
#include <entt.hpp>
class Scene;
class GLTFLoader {
public:
    static Scene* load(const std::string& path, MTL::Device* pDevice);
};
