#include "PhysicsSystem.hpp"
#include "Components.hpp"
#include <iostream>
#include <cstdarg>

namespace Paloma {

static void TraceImpl(const char *inFMT, ...) {
    va_list list;
    va_start(list, inFMT);
    char buffer[1024];
    vsnprintf(buffer, sizeof(buffer), inFMT, list);
    va_end(list);
    std::cout << "[Jolt] " << buffer << std::endl;
}

#ifdef JPH_ENABLE_ASSERTS
static bool AssertFailedImpl(const char *inExpression, const char *inMessage, const char *inFile, uint inLine) {
    std::cerr << "[Jolt Assert] " << inFile << ":" << inLine << ": (" << inExpression << ") " << (inMessage != nullptr ? inMessage : "") << std::endl;
    return true;
}
#endif

PhysicsSystem::PhysicsSystem() {
}

PhysicsSystem::~PhysicsSystem() {
    JPH::UnregisterTypes();
    delete JPH::Factory::sInstance;
    JPH::Factory::sInstance = nullptr;
    
    delete mPhysicsSystem;
    delete mJobSystem;
    delete mTempAllocator;
}

void PhysicsSystem::Init() {
    JPH::Trace = TraceImpl;
    JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = AssertFailedImpl;)

    JPH::RegisterDefaultAllocator();
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();

    mTempAllocator = new JPH::TempAllocatorImpl(10 * 1024 * 1024);
    mJobSystem = new JPH::JobSystemThreadPool(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, std::thread::hardware_concurrency() - 1);

    const uint cMaxBodies = 1024;
    const uint cNumBodyMutexes = 0;
    const uint cMaxBodyPairs = 1024;
    const uint cMaxContactConstraints = 1024;

    mPhysicsSystem = new JPH::PhysicsSystem();
    mPhysicsSystem->Init(cMaxBodies, cNumBodyMutexes, cMaxBodyPairs, cMaxContactConstraints, 
                        mBroadPhaseLayerInterface, mObjectVsBroadPhaseLayerFilter, mObjectVsObjectLayerFilter);
}

void PhysicsSystem::Update(float deltaTime, entt::registry& registry) {
    const int cCollisionSteps = 1;

    if (mPhysicsSystem) {
        mPhysicsSystem->Update(deltaTime, cCollisionSteps, mTempAllocator, mJobSystem);
    }

    auto view = registry.view<TransformComponent, RigidBodyComponent>();
    for (auto entity : view) {
        auto& transform = view.get<TransformComponent>(entity);
        auto& rb = view.get<RigidBodyComponent>(entity);
        JPH::BodyInterface& body_interface = mPhysicsSystem->GetBodyInterface();

        // 1. Если трансформ был изменен извне (например, через ImGui)
        if (transform.isDirty) {
            JPH::RVec3 pos(transform.position.x, transform.position.y, transform.position.z);
            JPH::Quat rot(transform.rotation.vector.x, transform.rotation.vector.y, transform.rotation.vector.z, transform.rotation.vector.w);
            
            body_interface.SetPositionAndRotation(rb.bodyID, pos, rot, JPH::EActivation::Activate);
            // Мы НЕ сбрасываем isDirty, так как updateWorldTransforms должен увидеть изменения 
            // для пересчета матрицы. Но физика в этом кадре больше ничего не делает.
        } 
        // 2. Иначе обновляем трансформ из физики
        else if (rb.motionType == JPH::EMotionType::Dynamic) {
            JPH::RVec3 pos = body_interface.GetCenterOfMassPosition(rb.bodyID);
            JPH::Quat rot = body_interface.GetRotation(rb.bodyID);

            // Проверяем, изменилась ли позиция, чтобы не спамить isDirty
            if (pos.GetX() != transform.position.x || pos.GetY() != transform.position.y || pos.GetZ() != transform.position.z) {
                transform.position = { pos.GetX(), pos.GetY(), pos.GetZ() };
                transform.rotation = simd_quaternion(rot.GetX(), rot.GetY(), rot.GetZ(), rot.GetW());
                transform.isDirty = true; // Сообщаем рендереру, что объект сдвинулся
            }
        }
    }
}

JPH::BodyID PhysicsSystem::CreateBox(const simd_float3& position, simd_quatf rotation, const simd_float3& halfExtent, JPH::EMotionType motionType, float restitution, float friction) {
    JPH::BodyInterface& body_interface = mPhysicsSystem->GetBodyInterface();
    
    JPH::BoxShapeSettings shape_settings(JPH::Vec3(halfExtent.x, halfExtent.y, halfExtent.z));
    JPH::ShapeSettings::ShapeResult shape_result = shape_settings.Create();
    JPH::ShapeRefC shape = shape_result.Get();

    JPH::ObjectLayer layer = (motionType == JPH::EMotionType::Static) ? Layers::NON_MOVING : Layers::MOVING;
    JPH::Quat jphRot(rotation.vector.x, rotation.vector.y, rotation.vector.z, rotation.vector.w);
    JPH::BodyCreationSettings settings(shape, JPH::RVec3(position.x, position.y, position.z), jphRot, motionType, layer);
    
    settings.mRestitution = restitution; 
    settings.mFriction = friction;
    
    JPH::BodyID body_id = body_interface.CreateAndAddBody(settings, JPH::EActivation::Activate);
    return body_id;
}

JPH::BodyID PhysicsSystem::CreateSphere(const simd_float3& position, simd_quatf rotation, float radius, JPH::EMotionType motionType, float restitution, float friction) {
    JPH::BodyInterface& body_interface = mPhysicsSystem->GetBodyInterface();
    
    JPH::SphereShapeSettings shape_settings(radius);
    JPH::ShapeSettings::ShapeResult shape_result = shape_settings.Create();
    JPH::ShapeRefC shape = shape_result.Get();

    JPH::ObjectLayer layer = (motionType == JPH::EMotionType::Static) ? Layers::NON_MOVING : Layers::MOVING;
    JPH::Quat jphRot(rotation.vector.x, rotation.vector.y, rotation.vector.z, rotation.vector.w);
    JPH::BodyCreationSettings settings(shape, JPH::RVec3(position.x, position.y, position.z), jphRot, motionType, layer);
    
    settings.mRestitution = restitution; 
    settings.mFriction = friction;
    
    JPH::BodyID body_id = body_interface.CreateAndAddBody(settings, JPH::EActivation::Activate);
    return body_id;
}

} // namespace Paloma
