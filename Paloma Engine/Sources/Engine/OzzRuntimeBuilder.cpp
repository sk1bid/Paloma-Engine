//
//  OzzRuntimeBuilder.cpp
//  Paloma Engine
//
//  Created by Gemini on 09.02.2026.
//

#include "OzzRuntimeBuilder.hpp"
#include <ozz/animation/offline/raw_skeleton.h>
#include <ozz/animation/offline/skeleton_builder.h>
#include <ozz/animation/offline/raw_animation.h>
#include <ozz/animation/offline/animation_builder.h>
#include <ozz/base/maths/transform.h>
#include <ozz/base/maths/quaternion.h>
#include <ozz/base/memory/unique_ptr.h>
#include <functional>
#include <iostream>

// Вспомогательная функция для извлечения трансформации узла
static ozz::math::Transform getTransform(const tinygltf::Node& node) {
    ozz::math::Transform transform = ozz::math::Transform::identity();
    if (node.translation.size() == 3) {
        transform.translation = ozz::math::Float3((float)node.translation[0], (float)node.translation[1], (float)node.translation[2]);
    }
    if (node.rotation.size() == 4) {
        transform.rotation = ozz::math::Quaternion((float)node.rotation[0], (float)node.rotation[1], (float)node.rotation[2], (float)node.rotation[3]);
    }
    if (node.scale.size() == 3) {
        transform.scale = ozz::math::Float3((float)node.scale[0], (float)node.scale[1], (float)node.scale[2]);
    }
    return transform;
}

OzzSkinData OzzRuntimeBuilder::buildSkeleton(const tinygltf::Model& model, int skinIndex) {
    if (skinIndex < 0 || skinIndex >= (int)model.skins.size()) return {};
    
    const auto& skin = model.skins[skinIndex];
    ozz::animation::offline::RawSkeleton raw_skeleton;
    OzzSkinData result;

    // 1. Собираем маппинг для быстрого поиска
    std::unordered_map<int, int> nodeToSkinIdx;
    for (int i = 0; i < (int)skin.joints.size(); ++i) {
        nodeToSkinIdx[skin.joints[i]] = i;
    }

    // 2. Функция для рекурсивного добавления костей
    std::function<void(int, ozz::animation::offline::RawSkeleton::Joint*)> processNode;
    processNode = [&](int nodeIdx, ozz::animation::offline::RawSkeleton::Joint* parentJoint) {
        const auto& node = model.nodes[nodeIdx];
        
        ozz::animation::offline::RawSkeleton::Joint* currentJoint = nullptr;
        
        if (nodeToSkinIdx.count(nodeIdx)) {
            ozz::animation::offline::RawSkeleton::Joint joint;
            joint.name = node.name.empty() ? "joint" : node.name.c_str();
            joint.transform = getTransform(node);
            
            if (parentJoint) {
                parentJoint->children.push_back(std::move(joint));
                currentJoint = &parentJoint->children.back();
            } else {
                raw_skeleton.roots.push_back(std::move(joint));
                currentJoint = &raw_skeleton.roots.back();
            }
        } else {
            // Если узел не кость, мы все равно идем глубже, так как дети могут быть костями
            currentJoint = parentJoint;
        }

        for (int childIdx : node.children) {
            processNode(childIdx, currentJoint);
        }
    };

    // Находим корни. В GLTF это либо корень сцены, либо skin.skeleton
    if (skin.skeleton >= 0) {
        processNode(skin.skeleton, nullptr);
    } else {
        // Если не указан, ищем узлы из skin.joints, у которых родитель НЕ в skin.joints
        for (int nodeIdx : skin.joints) {
            bool hasParentInSkin = false;
            for (int otherNodeIdx : skin.joints) {
                const auto& otherNode = model.nodes[otherNodeIdx];
                for (int child : otherNode.children) {
                    if (child == nodeIdx) {
                        hasParentInSkin = true;
                        break;
                    }
                }
                if (hasParentInSkin) break;
            }
            if (!hasParentInSkin) {
                processNode(nodeIdx, nullptr);
            }
        }
    }

    if (!raw_skeleton.Validate()) {
        std::cerr << "Ozz: Raw skeleton validation failed!" << std::endl;
        return {};
    }

    ozz::animation::offline::SkeletonBuilder builder;
    result.skeleton = builder(raw_skeleton);
    
    if (result.skeleton) {
        for (int i = 0; i < result.skeleton->num_joints(); ++i) {
            std::string jointName = result.skeleton->joint_names()[i];
            for (int nodeIdx : skin.joints) {
                if (model.nodes[nodeIdx].name == jointName) {
                    result.nodeToJoint[nodeIdx] = i;
                    break;
                }
            }
        }
    }

    return result;
}

ozz::unique_ptr<ozz::animation::Animation> OzzRuntimeBuilder::buildAnimation(
    const tinygltf::Model& model, int animIndex, 
    const ozz::animation::Skeleton& skeleton,
    const std::unordered_map<int, int>& nodeToJoint) {
    
    if (animIndex < 0 || animIndex >= (int)model.animations.size()) return nullptr;
    
    const auto& gltfAnim = model.animations[animIndex];
    ozz::animation::offline::RawAnimation raw_anim;
    raw_anim.name = gltfAnim.name.c_str();
    raw_anim.tracks.resize(skeleton.num_joints());

    float maxDuration = 0.0f;

    for (const auto& channel : gltfAnim.channels) {
        if (nodeToJoint.find(channel.target_node) == nodeToJoint.end()) continue;
        
        int jointIdx = nodeToJoint.at(channel.target_node);
        auto& track = raw_anim.tracks[jointIdx];
        const auto& sampler = gltfAnim.samplers[channel.sampler];
        
        std::vector<float> times = getFloatData(model, sampler.input);
        std::vector<float> values = getFloatData(model, sampler.output);

        if (times.empty()) continue;
        maxDuration = std::max(maxDuration, times.back());

        if (channel.target_path == "translation") {
            for (size_t i = 0; i < times.size(); ++i) {
                ozz::animation::offline::RawAnimation::TranslationKey key;
                key.time = times[i];
                key.value = ozz::math::Float3(values[i*3], values[i*3+1], values[i*3+2]);
                track.translations.push_back(key);
            }
        } else if (channel.target_path == "rotation") {
            for (size_t i = 0; i < times.size(); ++i) {
                ozz::animation::offline::RawAnimation::RotationKey key;
                key.time = times[i];
                key.value = ozz::math::Quaternion(values[i*4], values[i*4+1], values[i*4+2], values[i*4+3]);
                track.rotations.push_back(key);
            }
        } else if (channel.target_path == "scale") {
            for (size_t i = 0; i < times.size(); ++i) {
                ozz::animation::offline::RawAnimation::ScaleKey key;
                key.time = times[i];
                key.value = ozz::math::Float3(values[i*3], values[i*3+1], values[i*3+2]);
                track.scales.push_back(key);
            }
        }
    }

    raw_anim.duration = maxDuration;
    if (!raw_anim.Validate()) {
        std::cerr << "Ozz: Raw animation validation failed!" << std::endl;
        return nullptr;
    }

    ozz::animation::offline::AnimationBuilder builder;
    return builder(raw_anim);
}

std::vector<float> OzzRuntimeBuilder::getFloatData(const tinygltf::Model& model, int accessorIndex) {
    const auto& accessor = model.accessors[accessorIndex];
    const auto& bufferView = model.bufferViews[accessor.bufferView];
    const auto& buffer = model.buffers[bufferView.buffer];

    size_t stride = accessor.ByteStride(bufferView);
    size_t count = accessor.count;
    int numComponents = 1;
    if (accessor.type == TINYGLTF_TYPE_VEC2) numComponents = 2;
    else if (accessor.type == TINYGLTF_TYPE_VEC3) numComponents = 3;
    else if (accessor.type == TINYGLTF_TYPE_VEC4) numComponents = 4;

    std::vector<float> result(count * numComponents);
    const unsigned char* dataPtr = buffer.data.data() + bufferView.byteOffset + accessor.byteOffset;

    for (size_t i = 0; i < count; ++i) {
        const float* v = reinterpret_cast<const float*>(dataPtr + i * stride);
        for (int c = 0; c < numComponents; ++c) {
            result[i * numComponents + c] = v[c];
        }
    }
    return result;
}
