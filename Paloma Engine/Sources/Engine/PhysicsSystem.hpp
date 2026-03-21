#pragma once

// 1. Обязательные макросы Jolt (Синхронизация с libJolt.a)
#ifndef JPH_DEBUG_RENDERER
#define JPH_DEBUG_RENDERER
#endif

#ifndef JPH_PROFILE_ENABLED
#define JPH_PROFILE_ENABLED
#endif

#ifndef JPH_OBJECT_STREAM
#define JPH_OBJECT_STREAM
#endif

#ifndef JPH_DEBUG
#if defined(DEBUG) || defined(_DEBUG)
#define JPH_DEBUG
#endif
#endif

#include <sys/types.h>
#include <stdint.h>
typedef uint32_t uint;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef uint64_t uint64;

// 2. САМЫЙ ВАЖНЫЙ ВКЛЮЧАЕМЫЙ ФАЙЛ
#include <Jolt/Jolt.h>

// 3. Остальные заголовки Jolt
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyActivationListener.h>

#include <entt.hpp>
#include <simd/simd.h>
#include <vector>
#include <functional>

namespace Paloma {
    class JoltDebugRendererImpl;
    class PhysicsContactListener;

namespace Layers {
    static constexpr JPH::ObjectLayer NON_MOVING = 0;
    static constexpr JPH::ObjectLayer MOVING = 1;
    static constexpr JPH::uint NUM_LAYERS = 2;
}

namespace BroadPhaseLayers {
    static constexpr JPH::BroadPhaseLayer NON_MOVING(0);
    static constexpr JPH::BroadPhaseLayer MOVING(1);
    static constexpr JPH::uint NUM_LAYERS(2);
}

class BPLayerInterfaceImpl final : public JPH::BroadPhaseLayerInterface {
public:
    BPLayerInterfaceImpl() {
        mObjectToBroadPhase[Layers::NON_MOVING] = BroadPhaseLayers::NON_MOVING;
        mObjectToBroadPhase[Layers::MOVING] = BroadPhaseLayers::MOVING;
    }

    virtual JPH::uint GetNumBroadPhaseLayers() const override {
        return BroadPhaseLayers::NUM_LAYERS;
    }

    virtual JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer inLayer) const override {
        return mObjectToBroadPhase[inLayer];
    }

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    virtual const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer inLayer) const override {
        switch ((JPH::BroadPhaseLayer::Type)inLayer) {
            case (JPH::BroadPhaseLayer::Type)BroadPhaseLayers::NON_MOVING: return "NON_MOVING";
            case (JPH::BroadPhaseLayer::Type)BroadPhaseLayers::MOVING:     return "MOVING";
            default: return "INVALID";
        }
    }
#endif

private:
    JPH::BroadPhaseLayer mObjectToBroadPhase[Layers::NUM_LAYERS];
};

class ObjectVsBroadPhaseLayerFilterImpl : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    virtual bool ShouldCollide(JPH::ObjectLayer inLayer1, JPH::BroadPhaseLayer inLayer2) const override {
        switch (inLayer1) {
            case Layers::NON_MOVING: return inLayer2 == BroadPhaseLayers::MOVING;
            case Layers::MOVING:     return true;
            default: return false;
        }
    }
};

class ObjectLayerPairFilterImpl : public JPH::ObjectLayerPairFilter {
public:
    virtual bool ShouldCollide(JPH::ObjectLayer inLayer1, JPH::ObjectLayer inLayer2) const override {
        switch (inLayer1) {
            case Layers::NON_MOVING: return inLayer2 == Layers::MOVING;
            case Layers::MOVING:     return true;
            default: return false;
        }
    }
};

class PhysicsSystem {
public:
    friend class PhysicsContactListener;

    PhysicsSystem();
    ~PhysicsSystem();

    void Init(uint32_t threadCount = 0);
    void Update(float deltaTime, entt::registry& registry);
    void DrawDebug();

    /**
     * @brief Устанавливает колбэк на начало контакта двух сущностей.
     */
    void SetContactCallback(std::function<void(entt::entity, entt::entity)> callback) { mContactCallback = callback; }

    bool IsInitialized() const { return mIsInitialized; }

    JPH::BodyInterface& GetBodyInterface() { return mPhysicsSystem->GetBodyInterface(); }
    
    JPH::BodyID CreateBox(entt::entity entity, const simd_float3& position, simd_quatf rotation, const simd_float3& halfExtent, JPH::EMotionType motionType, float restitution = 0.0f, float friction = 0.2f);
    JPH::BodyID CreateSphere(entt::entity entity, const simd_float3& position, simd_quatf rotation, float radius, JPH::EMotionType motionType, float restitution = 0.0f, float friction = 0.2f);
    JPH::BodyID CreateCylinder(entt::entity entity, const simd_float3& position, simd_quatf rotation, float radius, float height, JPH::EMotionType motionType, float restitution = 0.0f, float friction = 0.2f);
    JPH::BodyID CreateConvexHull(entt::entity entity, const simd_float3& position, simd_quatf rotation, const std::vector<simd_float3>& vertices, JPH::EMotionType motionType, float restitution = 0.0f, float friction = 0.2f);

    /**
     * @brief Устанавливает разрешенные степени свободы для тела.
     */
    void SetAllowedDOFs(JPH::BodyID bodyID, JPH::EAllowedDOFs dofs);

private:
    JPH::TempAllocatorImpl* mTempAllocator = nullptr;
    JPH::JobSystemThreadPool* mJobSystem = nullptr;
    JPH::PhysicsSystem* mPhysicsSystem = nullptr;

    BPLayerInterfaceImpl mBroadPhaseLayerInterface;
    ObjectVsBroadPhaseLayerFilterImpl mObjectVsBroadPhaseLayerFilter;
    ObjectLayerPairFilterImpl mObjectVsObjectLayerFilter;

    JoltDebugRendererImpl* mDebugRenderer = nullptr;
    PhysicsContactListener* mContactListener = nullptr;
    std::function<void(entt::entity, entt::entity)> mContactCallback;
    bool mIsInitialized = false;
    entt::registry* mCurrentRegistry = nullptr;
};

} // namespace Paloma
