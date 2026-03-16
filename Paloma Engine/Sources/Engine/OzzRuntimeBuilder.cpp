//
//  OzzRuntimeBuilder.cpp
//  Paloma Engine
//
//  Created by Artem on 14.02.2026.
//

#include "OzzRuntimeBuilder.hpp"
#include "ResourceManager.hpp"
#include <ozz/animation/offline/raw_skeleton.h>
#include <ozz/animation/offline/skeleton_builder.h>
#include <ozz/animation/offline/raw_animation.h>
#include <ozz/animation/offline/animation_builder.h>
#include <ozz/base/maths/transform.h>
#include <ozz/base/maths/quaternion.h>
#include <ozz/base/memory/unique_ptr.h>
#include <functional>
#include <iostream>

static ozz::math::Transform getTransform(const cgltf_node& node) {
    ozz::math::Transform transform = ozz::math::Transform::identity();
    if (node.has_translation) {
        transform.translation = ozz::math::Float3(node.translation[0], node.translation[1], node.translation[2]);
    }
    if (node.has_rotation) {
        transform.rotation = ozz::math::Quaternion(node.rotation[0], node.rotation[1], node.rotation[2], node.rotation[3]);
    }
    if (node.has_scale) {
        transform.scale = ozz::math::Float3(node.scale[0], node.scale[1], node.scale[2]);
    }
    return transform;
}

OzzSkinData OzzRuntimeBuilder::buildSkeleton(const cgltf_data* data, int skinIndex) {
    if (skinIndex < 0 || (size_t)skinIndex >= data->skins_count) return {};

    const auto& skin = data->skins[skinIndex];
    ozz::animation::offline::RawSkeleton raw_skeleton;
    OzzSkinData result;

    std::unordered_map<const cgltf_node*, int> nodeToSkinIdx;
    for (size_t i = 0; i < skin.joints_count; ++i) {
        nodeToSkinIdx[skin.joints[i]] = (int)i;
    }

    std::function<void(const cgltf_node*, ozz::animation::offline::RawSkeleton::Joint*)> processNode;
    processNode = [&](const cgltf_node* node, ozz::animation::offline::RawSkeleton::Joint* parentJoint) {
        ozz::animation::offline::RawSkeleton::Joint* currentJoint = nullptr;

        if (nodeToSkinIdx.count(node)) {
            ozz::animation::offline::RawSkeleton::Joint joint;
            joint.name = node->name ? node->name : "joint";
            joint.transform = getTransform(*node);

            if (parentJoint) {
                parentJoint->children.push_back(std::move(joint));
                currentJoint = &parentJoint->children.back();
            } else {
                raw_skeleton.roots.push_back(std::move(joint));
                currentJoint = &raw_skeleton.roots.back();
            }
        } else {
            currentJoint = parentJoint;
        }

        for (size_t i = 0; i < node->children_count; ++i) {
            processNode(node->children[i], currentJoint);
        }
    };

    if (skin.skeleton) {
        processNode(skin.skeleton, nullptr);
    } else {
        // Find roots: nodes in joints array whose parent is not in joints array
        for (size_t i = 0; i < skin.joints_count; ++i) {
            const cgltf_node* node = skin.joints[i];
            bool hasParentInSkin = false;
            if (node->parent) {
                if (nodeToSkinIdx.count(node->parent)) hasParentInSkin = true;
            }
            if (!hasParentInSkin) {
                processNode(node, nullptr);
            }
        }
    }

    ozz::animation::offline::SkeletonBuilder builder;
    auto ozzSkeleton = builder(raw_skeleton);

    if (ozzSkeleton) {
        // Мы переносим владение скелетом в ResourceManager с кастомным делетером ozz::Delete
        auto sharedSkel = std::shared_ptr<ozz::animation::Skeleton>(ozzSkeleton.release(), [](ozz::animation::Skeleton* p) {
            ozz::Delete(p);
        });
        result.skeleton = Paloma::ResourceManager::Get().RegisterSkeleton(sharedSkel);
        
        auto* pSkel = Paloma::ResourceManager::Get().GetSkeleton(result.skeleton);
        if (pSkel) {
            for (int i = 0; i < pSkel->num_joints(); ++i) {
                std::string jointName = pSkel->joint_names()[i];
                result.nameToJoint[jointName] = i; 
                for (size_t j = 0; j < skin.joints_count; ++j) {
                    if (skin.joints[j]->name && std::string(skin.joints[j]->name) == jointName) {
                        result.nodeToJoint[skin.joints[j]] = i;
                        break;
                    }
                }
            }
        }
    } else {
        std::cerr << "Ozz: Failed to build skeleton!" << std::endl;
    }

    return result;
}

Paloma::AnimationHandle OzzRuntimeBuilder::buildAnimation(
    const cgltf_data* data, int animIndex,
    Paloma::SkeletonHandle skeletonHandle,
    const std::unordered_map<const cgltf_node*, int>& nodeToJoint,
    const std::unordered_map<std::string, int>& nameToJoint) {

    if (animIndex < 0 || (size_t)animIndex >= data->animations_count) return Paloma::AnimationHandle{0};

    auto* pSkel = Paloma::ResourceManager::Get().GetSkeleton(skeletonHandle);
    if (!pSkel) return Paloma::AnimationHandle{0};

    const auto& gltfAnim = data->animations[animIndex];
    ozz::animation::offline::RawAnimation raw_anim;
    
    if (gltfAnim.name) raw_anim.name = gltfAnim.name;
    raw_anim.tracks.resize(pSkel->num_joints());

    float maxDuration = 0.0f;

    for (size_t i = 0; i < gltfAnim.channels_count; ++i) {
        const auto& channel = gltfAnim.channels[i];
        if (!channel.target_node) continue;

        int jointIdx = -1;
        // 1. Поиск по указателю на ноду
        if (nodeToJoint.count(channel.target_node)) {
            jointIdx = nodeToJoint.at(channel.target_node);
        } 
        // 2. Поиск по имени ноды (важно для Mixamo)
        else if (channel.target_node->name && nameToJoint.count(channel.target_node->name)) {
            jointIdx = nameToJoint.at(channel.target_node->name);
        }

        if (jointIdx == -1) continue;
        auto& track = raw_anim.tracks[jointIdx];
        
        const auto& sampler = *channel.sampler;

        size_t count = sampler.input->count;
        std::vector<float> times(count);
        for(size_t t=0; t<count; ++t) cgltf_accessor_read_float(sampler.input, t, &times[t], 1);

        if (times.empty()) continue;
        maxDuration = std::max(maxDuration, times.back());

        if (channel.target_path == cgltf_animation_path_type_translation) {
            for (size_t k = 0; k < count; ++k) {
                ozz::animation::offline::RawAnimation::TranslationKey key;
                key.time = times[k];
                float v[3]; cgltf_accessor_read_float(sampler.output, k, v, 3);
                key.value = ozz::math::Float3(v[0], v[1], v[2]);
                track.translations.push_back(key);
            }
        } else if (channel.target_path == cgltf_animation_path_type_rotation) {
            for (size_t k = 0; k < count; ++k) {
                ozz::animation::offline::RawAnimation::RotationKey key;
                key.time = times[k];
                float v[4]; cgltf_accessor_read_float(sampler.output, k, v, 4);
                key.value = ozz::math::Quaternion(v[0], v[1], v[2], v[3]);
                track.rotations.push_back(key);
            }
        } else if (channel.target_path == cgltf_animation_path_type_scale) {
            for (size_t k = 0; k < count; ++k) {
                ozz::animation::offline::RawAnimation::ScaleKey key;
                key.time = times[k];
                float v[3]; cgltf_accessor_read_float(sampler.output, k, v, 3);
                key.value = ozz::math::Float3(v[0], v[1], v[2]);
                track.scales.push_back(key);
            }
        }
    }

    raw_anim.duration = maxDuration;
    
    int animatedTracks = 0;
    for (const auto& track : raw_anim.tracks) {
        if (!track.translations.empty() || !track.rotations.empty() || !track.scales.empty()) {
            animatedTracks++;
        }
    }
    std::cout << "[OzzBuilder] Animation '" << (raw_anim.name.c_str() ? raw_anim.name.c_str() : "unnamed") 
              << "' built: " << animatedTracks << " animated tracks out of " << raw_anim.tracks.size() << " total. Duration: " << maxDuration << "s" << std::endl;

    if (!raw_anim.Validate()) {
        std::cerr << "Ozz: Raw animation validation failed!" << std::endl;
        return Paloma::AnimationHandle{0};
    }

    ozz::animation::offline::AnimationBuilder builder;
    auto ozzAnimation = builder(raw_anim);
    
    // Оборачиваем в shared_ptr с кастомным делетером
    auto sharedAnim = std::shared_ptr<ozz::animation::Animation>(ozzAnimation.release(), [](ozz::animation::Animation* p) {
        ozz::Delete(p);
    });
    return Paloma::ResourceManager::Get().RegisterAnimation(sharedAnim);
}
