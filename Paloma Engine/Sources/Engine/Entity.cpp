#include "Entity.hpp"
#include "World.hpp"
#include "PhysicsSystem.hpp"
#include "ResourceManager.hpp"
#include "Mesh.hpp"

namespace Paloma {

Entity& Entity::AddPhysicsBox(simd_float3 halfExtents, JPH::EMotionType motionType, float restitution, float friction) {
    if (!IsValid()) return *this;
    
    // Получаем текущую позицию и вращение для начального размещения
    simd_float3 startPos = {0,0,0};
    simd_quatf startRot = simd_quaternion(0.0f, 0.0f, 0.0f, 1.0f);
    if (Has<TransformComponent>()) {
        auto& tc = Get<TransformComponent>();
        startPos = tc.position;
        startRot = tc.rotation;
    }
    
    auto bodyID = World::Get().GetPhysics().CreateBox(_entityHandle, startPos, startRot, halfExtents, motionType, restitution, friction);
    Add<RigidBodyComponent>(bodyID, motionType);
    return *this;
}

Entity& Entity::AddPhysicsSphere(float radius, JPH::EMotionType motionType, float restitution, float friction) {
    if (!IsValid()) return *this;
    
    simd_float3 startPos = {0,0,0};
    simd_quatf startRot = simd_quaternion(0.0f, 0.0f, 0.0f, 1.0f);
    if (Has<TransformComponent>()) {
        auto& tc = Get<TransformComponent>();
        startPos = tc.position;
        startRot = tc.rotation;
    }
    
    auto bodyID = World::Get().GetPhysics().CreateSphere(_entityHandle, startPos, startRot, radius, motionType, restitution, friction);
    Add<RigidBodyComponent>(bodyID, motionType);
    return *this;
}

Entity& Entity::AddPhysicsCylinder(float radius, float height, JPH::EMotionType motionType, float restitution, float friction) {
    if (!IsValid()) return *this;
    
    simd_float3 startPos = {0,0,0};
    simd_quatf startRot = simd_quaternion(0.0f, 0.0f, 0.0f, 1.0f);
    if (Has<TransformComponent>()) {
        auto& tc = Get<TransformComponent>();
        startPos = tc.position;
        startRot = tc.rotation;
    }
    
    auto bodyID = World::Get().GetPhysics().CreateCylinder(_entityHandle, startPos, startRot, radius, height, motionType, restitution, friction);
    Add<RigidBodyComponent>(bodyID, motionType);
    return *this;
}

Entity& Entity::AddPhysicsConvex(MeshHandle mesh, JPH::EMotionType motionType, float restitution, float friction) {
    if (!IsValid()) return *this;
    
    // Пока цилиндр как замена для конуса биты (наиболее близкий быстрый шейп)
    AddPhysicsCylinder(0.8f, 0.5f, motionType, restitution, friction);
    return *this;
}

Entity& Entity::SetLinearVelocity(simd_float3 velocity) {
    if (!IsValid() || !Has<RigidBodyComponent>()) return *this;
    auto& rb = Get<RigidBodyComponent>();
    World::Get().GetPhysics().GetBodyInterface().SetLinearVelocity(rb.bodyID, JPH::Vec3(velocity.x, velocity.y, velocity.z));
    return *this;
}

Entity& Entity::AddImpulse(simd_float3 impulse) {
    if (!IsValid() || !Has<RigidBodyComponent>()) return *this;
    auto& rb = Get<RigidBodyComponent>();
    World::Get().GetPhysics().GetBodyInterface().AddImpulse(rb.bodyID, JPH::Vec3(impulse.x, impulse.y, impulse.z));
    return *this;
}

Entity& Entity::SetAllowedDOFs(bool transX, bool transY, bool transZ, bool rotX, bool rotY, bool rotZ) {
    if (!IsValid() || !Has<RigidBodyComponent>()) return *this;
    auto& rb = Get<RigidBodyComponent>();
    
    // Формируем маску AllowedDOFs
    uint32_t dofs = 0;
    if (transX) dofs |= (uint32_t)JPH::EAllowedDOFs::TranslationX;
    if (transY) dofs |= (uint32_t)JPH::EAllowedDOFs::TranslationY;
    if (transZ) dofs |= (uint32_t)JPH::EAllowedDOFs::TranslationZ;
    if (rotX) dofs |= (uint32_t)JPH::EAllowedDOFs::RotationX;
    if (rotY) dofs |= (uint32_t)JPH::EAllowedDOFs::RotationY;
    if (rotZ) dofs |= (uint32_t)JPH::EAllowedDOFs::RotationZ;
    
    World::Get().GetPhysics().SetAllowedDOFs(rb.bodyID, (JPH::EAllowedDOFs)dofs);
    
    return *this;
}

Entity& Entity::SetMotionQuality(bool useCCD) {
    if (!IsValid() || !Has<RigidBodyComponent>()) return *this;
    auto& rb = Get<RigidBodyComponent>();
    auto quality = useCCD ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
    World::Get().GetPhysics().GetBodyInterface().SetMotionQuality(rb.bodyID, quality);
    return *this;
}

} // namespace Paloma
