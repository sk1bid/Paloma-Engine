//
//  Scene.cpp
//  Paloma Engine
//
//  Created by Artem on 20.01.2026.
//

#include "Scene.hpp"
#include "GLTFLoader.hpp"

Scene* Scene::load(const std::string& path, MTL::Device* pDevice) {
    return GLTFLoader::load(path, pDevice);
}
