#pragma once
#include <entt.hpp>
#include <simd/simd.h>
#include "Components.hpp"

namespace Paloma {

/**
 * @brief Entity — удобная обертка над entt::entity.
 * Позволяет управлять компонентами и трансформациями в объектно-ориентированном стиле.
 */
class Entity {
public:
    Entity() = default;
    Entity(entt::entity handle, entt::registry* registry)
        : _entityHandle(handle), _registry(registry) {}

    // --- Управление компонентами ---
    
    template <typename T, typename... Args>
    T& Add(Args&&... args) {
        return _registry->emplace<T>(_entityHandle, std::forward<Args>(args)...);
    }

    template <typename T>
    T& Get() {
        return _registry->get<T>(_entityHandle);
    }

    template <typename T>
    bool Has() {
        return _registry->all_of<T>(_entityHandle);
    }

    template <typename T>
    void Remove() {
        _registry->remove<T>(_entityHandle);
    }

    // --- Быстрый доступ к Трансформации (Raylib style) ---

    simd_float3 GetPosition() {
        if (auto* tc = _registry->try_get<TransformComponent>(_entityHandle)) {
            return tc->position;
        }
        return {0,0,0};
    }

    Entity& SetPosition(simd_float3 pos) {
        if (auto* tc = _registry->try_get<TransformComponent>(_entityHandle)) {
            tc->position = pos;
            tc->isDirty = true;
        }
        return *this;
    }

    Entity& SetScale(simd_float3 scale) {
        if (auto* tc = _registry->try_get<TransformComponent>(_entityHandle)) {
            tc->scale = scale;
            tc->isDirty = true;
        }
        return *this;
    }

    Entity& SetRotation(simd_quatf rot) {
        if (auto* tc = _registry->try_get<TransformComponent>(_entityHandle)) {
            tc->rotation = rot;
            tc->isDirty = true;
        }
        return *this;
    }

    Entity& SetMaterial(Paloma::MaterialHandle mat, size_t submeshIndex = 0) {
        if (!Has<MaterialOverrideComponent>()) {
            Add<MaterialOverrideComponent>();
        }
        auto& overrideComp = Get<MaterialOverrideComponent>();
        if (overrideComp.materials.size() <= submeshIndex) {
            overrideComp.materials.resize(submeshIndex + 1, Paloma::MaterialHandle{0});
        }
        overrideComp.materials[submeshIndex] = mat;
        return *this;
    }

    // --- Логика ---

    Entity& AddScript(std::function<void(Entity, float)> script) {
        if (IsValid() && script) {
            Add<NativeScriptComponent>(std::move(script));
        }
        return *this;
    }

    // --- Физика (Jolt) ---

    Entity& AddPhysicsBox(simd_float3 halfExtents, JPH::EMotionType motionType = JPH::EMotionType::Dynamic, float restitution = 0.0f, float friction = 0.2f);
    Entity& AddPhysicsSphere(float radius, JPH::EMotionType motionType = JPH::EMotionType::Dynamic, float restitution = 0.0f, float friction = 0.2f);
    Entity& AddPhysicsCylinder(float radius, float height, JPH::EMotionType motionType = JPH::EMotionType::Dynamic, float restitution = 0.0f, float friction = 0.2f);
    Entity& AddPhysicsTruncatedCone(float radiusBottom, float radiusTop, float height, JPH::EMotionType motionType = JPH::EMotionType::Dynamic, float restitution = 0.0f, float friction = 0.2f);
    Entity& AddPhysicsConvex(MeshHandle mesh, JPH::EMotionType motionType = JPH::EMotionType::Dynamic, float restitution = 0.0f, float friction = 0.2f);

    /**
     * @brief Устанавливает линейную скорость тела.
     */
    Entity& SetLinearVelocity(simd_float3 velocity);

    /**
     * @brief Прикладывает импульс в центре масс.
     */
    Entity& AddImpulse(simd_float3 impulse);

    /**
     * @brief Ограничивает степени свободы тела (Degrees of Freedom).
     * Полезно для создания 2D-игр в 3D (lockZ), аэрохоккея (lockY) или стабилизации вращения.
     */
    Entity& SetAllowedDOFs(bool transX, bool transY, bool transZ, bool rotX, bool rotY, bool rotZ);

    /**
     * @brief Включает или выключает непрерывное детектирование коллизий (CCD).
     * Полезно для быстро движущихся объектов (например, шайбы), чтобы они не пролетали сквозь стены.
     */
    Entity& SetMotionQuality(bool useCCD);

    // --- Утилиты ---

    std::string GetName() {
        if (auto* nc = _registry->try_get<NameComponent>(_entityHandle)) {
            return nc->name;
        }
        return "";
    }

    bool IsValid() const { 
        return _entityHandle != entt::null && _registry != nullptr && _registry->valid(_entityHandle); 
    }

    operator entt::entity() const { return _entityHandle; }
    operator uint32_t() const { return (uint32_t)_entityHandle; }

private:
    entt::entity _entityHandle{ entt::null };
    entt::registry* _registry{ nullptr };
};

} // namespace Paloma
