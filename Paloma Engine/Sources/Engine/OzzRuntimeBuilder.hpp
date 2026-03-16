//
//  OzzRuntimeBuilder.hpp
//  Paloma Engine
//
//  Created by Artem on 14.02.2026.
//

#pragma once

#include "cgltf.h"
#include "Handle.hpp"
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/animation/runtime/animation.h>
#include <ozz/base/memory/unique_ptr.h>
#include <unordered_map>
#include <vector>
#include <string>

struct OzzSkinData {
    Paloma::SkeletonHandle skeleton;
    // Маппинг: указатель на узел cgltf -> индекс кости в Ozz
    std::unordered_map<const cgltf_node*, int> nodeToJoint;
    // Маппинг: имя узла -> индекс кости в Ozz (для Mixamo и сложных иерархий)
    std::unordered_map<std::string, int> nameToJoint;
    // Анимации, созданные именно для этого скелета
    std::vector<Paloma::AnimationHandle> animations;
};

class OzzRuntimeBuilder {
public:
    // Создает скелет из указанного skin в модели cgltf и регистрирует в ResourceManager
    static OzzSkinData buildSkeleton(const cgltf_data* data, int skinIndex);

    // Создает анимацию для конкретного скелета и регистрирует в ResourceManager
    static Paloma::AnimationHandle buildAnimation(
        const cgltf_data* data,
        int animIndex,
        Paloma::SkeletonHandle skeletonHandle,
        const std::unordered_map<const cgltf_node*, int>& nodeToJoint,
        const std::unordered_map<std::string, int>& nameToJoint);
};
