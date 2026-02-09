//
//  OzzRuntimeBuilder.hpp
//  Paloma Engine
//
//  Created by Gemini on 09.02.2026.
//

#pragma once

#include "tiny_gltf.h"
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/animation/runtime/animation.h>
#include <ozz/base/memory/unique_ptr.h>
#include <memory>
#include <unordered_map>
#include <string>
#include <vector>

struct OzzSkinData {
    ozz::unique_ptr<ozz::animation::Skeleton> skeleton;
    // Маппинг: индекс узла GLTF -> индекс кости в Ozz
    std::unordered_map<int, int> nodeToJoint;
};

class OzzRuntimeBuilder {
public:
    // Создает скелет из указанного skin в модели GLTF
    static OzzSkinData buildSkeleton(const tinygltf::Model& model, int skinIndex);
    
    // Создает анимацию для конкретного скелета
    static ozz::unique_ptr<ozz::animation::Animation> buildAnimation(
        const tinygltf::Model& model, 
        int animIndex, 
        const ozz::animation::Skeleton& skeleton,
        const std::unordered_map<int, int>& nodeToJoint);

private:
    // Помощник для получения данных из аксессоров
    static std::vector<float> getFloatData(const tinygltf::Model& model, int accessorIndex);
};
