#include "Entity.hpp"
#include "World.hpp"
#include "PhysicsSystem.hpp"
#include "ResourceManager.hpp"
#include "Mesh.hpp"

namespace Paloma {

void Entity::AddPhysicsBox(simd_float3 halfExtents, JPH::EMotionType motionType, float restitution, float friction) {
    if (!IsValid()) return;
    
    // Получаем текущую позицию и вращение для начального размещения
    simd_float3 startPos = {0,0,0};
    simd_quatf startRot = simd_quaternion(0.0f, 0.0f, 0.0f, 1.0f);
    if (Has<TransformComponent>()) {
        auto& tc = Get<TransformComponent>();
        startPos = tc.position;
        startRot = tc.rotation;
    }
    
    auto bodyID = World::Get().GetPhysics().CreateBox(startPos, startRot, halfExtents, motionType, restitution, friction);
    Add<RigidBodyComponent>(bodyID, motionType);
}

void Entity::AddPhysicsSphere(float radius, JPH::EMotionType motionType, float restitution, float friction) {
    if (!IsValid()) return;
    
    simd_float3 startPos = {0,0,0};
    simd_quatf startRot = simd_quaternion(0.0f, 0.0f, 0.0f, 1.0f);
    if (Has<TransformComponent>()) {
        auto& tc = Get<TransformComponent>();
        startPos = tc.position;
        startRot = tc.rotation;
    }
    
    auto bodyID = World::Get().GetPhysics().CreateSphere(startPos, startRot, radius, motionType, restitution, friction);
    Add<RigidBodyComponent>(bodyID, motionType);
}

void Entity::AddPhysicsCylinder(float radius, float height, JPH::EMotionType motionType, float restitution, float friction) {
    if (!IsValid()) return;
    
    simd_float3 startPos = {0,0,0};
    simd_quatf startRot = simd_quaternion(0.0f, 0.0f, 0.0f, 1.0f);
    if (Has<TransformComponent>()) {
        auto& tc = Get<TransformComponent>();
        startPos = tc.position;
        startRot = tc.rotation;
    }
    
    auto bodyID = World::Get().GetPhysics().CreateCylinder(startPos, startRot, radius, height, motionType, restitution, friction);
    Add<RigidBodyComponent>(bodyID, motionType);
}

void Entity::AddPhysicsConvex(MeshHandle mesh, JPH::EMotionType motionType, float restitution, float friction) {
    if (!IsValid()) return;
    
    // Пока цилиндр как замена для конуса биты (наиболее близкий быстрый шейп)
    AddPhysicsCylinder(0.8f, 0.5f, motionType, restitution, friction);
}

} // namespace Paloma
