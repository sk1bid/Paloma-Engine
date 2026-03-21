//
//  Components.hpp
//  Paloma Engine
//

#pragma once
#include <string>
#include <memory>
#include <vector>
#include <simd/simd.h>
#include <entt.hpp>
#include <Metal/Metal.hpp>

#include "OzzPlayer.hpp"
#include "Handle.hpp"

class Mesh;

struct NameComponent {
    std::string name;
};

// Системное решение для хранения 3D векторов:
// Структура гарантирует адресуемость полей для ImGui и совместимость с simd_float3
struct simd_packed_float3 {
    float x, y, z;

    // Конструкторы для удобства
    simd_packed_float3() : x(0), y(0), z(0) {}
    simd_packed_float3(float _x, float _y, float _z) : x(_x), y(_y), z(_z) {}
    simd_packed_float3(simd_float3 v) : x(v.x), y(v.y), z(v.z) {}

    // Автоматическое преобразование в математический simd_float3
    operator simd_float3() const { return {x, y, z}; }
};

struct TransformComponent {
    simd_packed_float3 position;
    simd_quatf  rotation = simd_quaternion(0.0f, 0.0f, 0.0f, 1.0f);
    simd_packed_float3 scale = {1, 1, 1};
    
    simd_float4x4 local = matrix_identity_float4x4;
    bool isDirty = true;
};

#ifndef JPH_DEBUG_RENDERER
#define JPH_DEBUG_RENDERER
#endif

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/MotionType.h>

struct RigidBodyComponent {
    JPH::BodyID bodyID;
    JPH::EMotionType motionType;
};

struct WorldTransformComponent {
    simd_float4x4 world = matrix_identity_float4x4;
};

struct HierarchyComponent {
    entt::entity parent = entt::null;
    std::vector<entt::entity> children;
};

struct MeshComponent {
    Paloma::MeshHandle mesh;
};

struct MaterialOverrideComponent {
    std::vector<Paloma::MaterialHandle> materials;
};

struct CameraComponent {
    float fov = 45.0f;
    float nearZ = 0.1f;
    float farZ = 1000.0f;
    bool isPerspective = true;
};

struct AnimationPlayerComponent {
    int animationIndex = 0;
    float currentTime = 0.0f;
    float speed = 1.0f;
    bool isPlaying = true;
    bool loop = true;
};

struct SkeletonComponent {
    Paloma::SkeletonHandle skeleton;
    NS::SharedPtr<MTL::Buffer> jointBuffer;
};

#include <ozz/animation/runtime/skeleton.h>
#include <ozz/animation/runtime/animation.h>
#include <ozz/base/memory/unique_ptr.h>
#include "Animation.hpp"
#include "ShaderStructures.h"

/**
 * @brief Глобальный контекст ресурсов сцены.
 * @deprecated Роль перенесена в ResourceManager.
 */
struct SceneResourceContext {
    std::vector<std::shared_ptr<ozz::animation::Skeleton>> ozzSkeletons;
    std::vector<std::shared_ptr<ozz::animation::Animation>> ozzAnimations;
    std::vector<AnimationResource> animations; 
};

struct SceneMetadata {
    entt::entity rootEntity = entt::null;
    entt::entity activeCamera = entt::null;
    
    std::vector<Light> lights;
    Paloma::EnvironmentHandle environment;
};

struct AnimatorComponent {
    OzzPlayer player;
    Paloma::AnimationHandle animation;
};

#include <functional>

namespace Paloma { class Entity; }

struct NativeScriptComponent {
    std::function<void(Paloma::Entity, float)> script;
};
