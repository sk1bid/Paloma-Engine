//
//  Components.hpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#pragma once
#include <string>
#include <memory>
#include <vector>
#include <simd/simd.h>
#include <entt.hpp>
#include <Metal/Metal.hpp>

#include "OzzPlayer.hpp"

class Mesh;

struct NameComponent {
    std::string name;
};

struct TransformComponent {
    simd_float4x4 local = matrix_identity_float4x4;
    bool isDirty = true;
};

struct WorldTransformComponent {
    simd_float4x4 world = matrix_identity_float4x4;
};

struct HierarchyComponent {
    entt::entity parent = entt::null;
    std::vector<entt::entity> children;
};

struct MeshComponent {
    std::shared_ptr<Mesh> mesh;
};

struct SkeletonComponent {
    const ozz::animation::Skeleton* pSkeleton = nullptr;
    NS::SharedPtr<MTL::Buffer> jointBuffer;
};

struct AnimatorComponent {
    OzzPlayer player;
    const ozz::animation::Animation* pAnimation = nullptr;
};
