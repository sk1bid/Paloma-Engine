//
//  OzzRuntimeBuilder.hpp
//  Paloma Engine
//
//  Created by Artem on 14.02.2026.
//

#pragma once

#include "cgltf.h"
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/animation/runtime/animation.h>
#include <ozz/base/memory/unique_ptr.h>
#include <unordered_map>
#include <vector>
#include <string>

struct OzzSkinData {
    ozz::unique_ptr<ozz::animation::Skeleton> skeleton;
    // Маппинг: указатель на узел cgltf -> индекс кости в Ozz
    std::unordered_map<const cgltf_node*, int> nodeToJoint;
    // Маппинг: имя узла -> индекс кости в Ozz (для Mixamo и сложных иерархий)
    std::unordered_map<std::string, int> nameToJoint;
    // Анимации, созданные именно для этого скелета
    std::vector<ozz::unique_ptr<ozz::animation::Animation>> animations;
};

class OzzRuntimeBuilder {
public:
    // Создает скелет из указанного skin в модели cgltf
    static OzzSkinData buildSkeleton(const cgltf_data* data, int skinIndex);

    // Создает анимацию для конкретного скелета
    static ozz::unique_ptr<ozz::animation::Animation> buildAnimation(
        const cgltf_data* data,
        int animIndex,
        const ozz::animation::Skeleton& skeleton,
        const std::unordered_map<const cgltf_node*, int>& nodeToJoint,
        const std::unordered_map<std::string, int>& nameToJoint);
};
