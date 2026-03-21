#include "PhysicsSystem.hpp"
#include "Components.hpp"
#include "JoltDebugRenderer.hpp"
#include <Jolt/Physics/Body/BodyManager.h>
#include <Jolt/Renderer/DebugRenderer.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <iostream>
#include <cstdarg>

namespace Paloma {

class PhysicsContactListener : public JPH::ContactListener {
public:
    PhysicsContactListener(PhysicsSystem* system) : mSystem(system) {}

    virtual void OnContactAdded(const JPH::Body &inBody1, const JPH::Body &inBody2, const JPH::ContactManifold &inManifold, JPH::ContactSettings &ioSettings) override {
        if (mSystem->mContactCallback) {
            entt::entity e1 = (entt::entity)inBody1.GetUserData();
            entt::entity e2 = (entt::entity)inBody2.GetUserData();
            mSystem->mContactCallback(e1, e2);
        }
    }

private:
    PhysicsSystem* mSystem;
};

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
    
    delete mContactListener;
    delete mDebugRenderer;
    delete mPhysicsSystem;
    delete mJobSystem;
    delete mTempAllocator;
}

void PhysicsSystem::Init(uint32_t threadCount) {
    if (mIsInitialized) return;

    JPH::Trace = TraceImpl;
    JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = AssertFailedImpl;)

    JPH::RegisterDefaultAllocator();
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();

    mTempAllocator = new JPH::TempAllocatorImpl(10 * 1024 * 1024);
    
    // Универсальная логика: используем заданное число потоков или все доступные
    uint numThreads = (threadCount > 0) ? threadCount : (std::thread::hardware_concurrency() - 1);
    mJobSystem = new JPH::JobSystemThreadPool(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, (int)numThreads);

    const uint cMaxBodies = 1024;
    const uint cNumBodyMutexes = 0;
    const uint cMaxBodyPairs = 1024;
    const uint cMaxContactConstraints = 1024;

    mPhysicsSystem = new JPH::PhysicsSystem();
    mPhysicsSystem->Init(cMaxBodies, cNumBodyMutexes, cMaxBodyPairs, cMaxContactConstraints, 
                        mBroadPhaseLayerInterface, mObjectVsBroadPhaseLayerFilter, mObjectVsObjectLayerFilter);

    // Устанавливаем гравитацию по умолчанию
    mPhysicsSystem->SetGravity(JPH::Vec3(0, -9.81f, 0));

    // Настраиваем слушателя контактов
    mContactListener = new PhysicsContactListener(this);
    mPhysicsSystem->SetContactListener(mContactListener);

    if (JPH::DebugRenderer::sInstance == nullptr) {
        mDebugRenderer = new JoltDebugRendererImpl();
    } else {
        mDebugRenderer = nullptr;
    }
    mIsInitialized = true;
}

void PhysicsSystem::Update(float deltaTime, entt::registry& registry) {
    const int cCollisionSteps = 4; // Увеличиваем точность в 4 раза для быстрых объектов
    JPH::BodyInterface& body_interface = mPhysicsSystem->GetBodyInterface();

    // 1. СИНХРОНИЗАЦИЯ ДО ШАГА ФИЗИКИ: 
    auto dirtyView = registry.view<TransformComponent, RigidBodyComponent>();
    for (auto entity : dirtyView) {
        auto& transform = dirtyView.get<TransformComponent>(entity);
        if (transform.isDirty) {
            auto& rb = dirtyView.get<RigidBodyComponent>(entity);
            
            JPH::RVec3 currentJoltPos = body_interface.GetPosition(rb.bodyID);
            
            // Если это кинематическое тело (БИТА), рассчитываем скорость для удара
            if (rb.motionType == JPH::EMotionType::Kinematic && deltaTime > 0.0f) {
                JPH::Vec3 newPos(transform.position.x, transform.position.y, transform.position.z);
                JPH::Vec3 velocity = (newPos - currentJoltPos) / deltaTime;
                
                // Ограничиваем безумные скорости при телепортации
                float maxVel = 100.0f;
                if (velocity.LengthSq() > maxVel * maxVel) {
                    velocity = velocity.Normalized() * maxVel;
                }
                
                body_interface.SetLinearVelocity(rb.bodyID, velocity);
            }

            // Проверяем, действительно ли нам нужно телепортировать тело.
            if (std::abs(transform.position.x - currentJoltPos.GetX()) > 0.001f ||
                std::abs(transform.position.y - currentJoltPos.GetY()) > 0.001f ||
                std::abs(transform.position.z - currentJoltPos.GetZ()) > 0.001f) 
            {
                JPH::RVec3 pos(transform.position.x, transform.position.y, transform.position.z);
                JPH::Quat rot(transform.rotation.vector.x, transform.rotation.vector.y, transform.rotation.vector.z, transform.rotation.vector.w);
                body_interface.SetPositionAndRotation(rb.bodyID, pos, rot, JPH::EActivation::Activate);
            }
        }
    }

    // 2. ШАГ СИМУЛЯЦИИ
    if (mPhysicsSystem) {
        mPhysicsSystem->Update(deltaTime, cCollisionSteps, mTempAllocator, mJobSystem);
    }

    // 3. ОБРАТНАЯ СИНХРОНИЗАЦИЯ:
    // Обновляем трансформ из результатов физики для всех движущихся тел.
    auto view = registry.view<TransformComponent, RigidBodyComponent>();
    for (auto entity : view) {
        auto& transform = view.get<TransformComponent>(entity);
        auto& rb = view.get<RigidBodyComponent>(entity);

        if (rb.motionType == JPH::EMotionType::Dynamic || rb.motionType == JPH::EMotionType::Kinematic) {
            JPH::RVec3 pos = body_interface.GetCenterOfMassPosition(rb.bodyID);
            JPH::Quat rot = body_interface.GetRotation(rb.bodyID);

            // Проверяем, изменилась ли позиция, чтобы не спамить isDirty
            if (std::abs(pos.GetX() - transform.position.x) > 0.0001f || 
                std::abs(pos.GetY() - transform.position.y) > 0.0001f || 
                std::abs(pos.GetZ() - transform.position.z) > 0.0001f) 
            {
                transform.position = { pos.GetX(), pos.GetY(), pos.GetZ() };
                transform.rotation = simd_quaternion(rot.GetX(), rot.GetY(), rot.GetZ(), rot.GetW());
                transform.isDirty = true; // Сообщаем рендереру, что объект сдвинулся
            }
        }
    }
}

void PhysicsSystem::DrawDebug() {
    if (mPhysicsSystem && mDebugRenderer) {
        // Устанавливаем позицию камеры для расчета LOD в Jolt
        mDebugRenderer->SetCameraPos(JPH::RVec3::sZero());

        JPH::BodyManager::DrawSettings settings;
        settings.mDrawShape = true;
        settings.mDrawBoundingBox = true;           // Показывать границы (AABB)
        settings.mDrawCenterOfMassTransform = true;  // Показывать центр масс и локальные оси
        settings.mDrawWorldTransform = true;
        settings.mDrawVelocity = true;               // Показывать векторы скорости
        
        mPhysicsSystem->DrawBodies(settings, mDebugRenderer);
    }
}

JPH::BodyID PhysicsSystem::CreateBox(entt::entity entity, const simd_float3& position, simd_quatf rotation, const simd_float3& halfExtent, JPH::EMotionType motionType, float restitution, float friction) {
    JPH::BodyInterface& body_interface = mPhysicsSystem->GetBodyInterface();
    
    JPH::BoxShapeSettings shape_settings(JPH::Vec3(halfExtent.x, halfExtent.y, halfExtent.z));
    JPH::ShapeSettings::ShapeResult shape_result = shape_settings.Create();
    JPH::ShapeRefC shape = shape_result.Get();

    JPH::ObjectLayer layer = (motionType == JPH::EMotionType::Static) ? Layers::NON_MOVING : Layers::MOVING;
    JPH::Quat jphRot(rotation.vector.x, rotation.vector.y, rotation.vector.z, rotation.vector.w);
    JPH::BodyCreationSettings settings(shape, JPH::RVec3(position.x, position.y, position.z), jphRot, motionType, layer);
    
    settings.mRestitution = restitution; 
    settings.mFriction = friction;
    settings.mUserData = (uint64_t)entity;
    
    JPH::BodyID body_id = body_interface.CreateAndAddBody(settings, JPH::EActivation::Activate);
    return body_id;
}

JPH::BodyID PhysicsSystem::CreateSphere(entt::entity entity, const simd_float3& position, simd_quatf rotation, float radius, JPH::EMotionType motionType, float restitution, float friction) {
    JPH::BodyInterface& body_interface = mPhysicsSystem->GetBodyInterface();
    
    JPH::SphereShapeSettings shape_settings(radius);
    JPH::ShapeSettings::ShapeResult shape_result = shape_settings.Create();
    JPH::ShapeRefC shape = shape_result.Get();

    JPH::ObjectLayer layer = (motionType == JPH::EMotionType::Static) ? Layers::NON_MOVING : Layers::MOVING;
    JPH::Quat jphRot(rotation.vector.x, rotation.vector.y, rotation.vector.z, rotation.vector.w);
    JPH::BodyCreationSettings settings(shape, JPH::RVec3(position.x, position.y, position.z), jphRot, motionType, layer);
    
    settings.mRestitution = restitution; 
    settings.mFriction = friction;
    settings.mUserData = (uint64_t)entity;
    
    JPH::BodyID body_id = body_interface.CreateAndAddBody(settings, JPH::EActivation::Activate);
    return body_id;
}

JPH::BodyID PhysicsSystem::CreateCylinder(entt::entity entity, const simd_float3& position, simd_quatf rotation, float radius, float height, JPH::EMotionType motionType, float restitution, float friction) {
    JPH::BodyInterface& body_interface = mPhysicsSystem->GetBodyInterface();
    
    JPH::CylinderShapeSettings shape_settings(height * 0.5f, radius);
    JPH::ShapeSettings::ShapeResult shape_result = shape_settings.Create();
    JPH::ShapeRefC shape = shape_result.Get();

    JPH::ObjectLayer layer = (motionType == JPH::EMotionType::Static) ? Layers::NON_MOVING : Layers::MOVING;
    JPH::Quat jphRot(rotation.vector.x, rotation.vector.y, rotation.vector.z, rotation.vector.w);
    JPH::BodyCreationSettings settings(shape, JPH::RVec3(position.x, position.y, position.z), jphRot, motionType, layer);
    
    settings.mRestitution = restitution; 
    settings.mFriction = friction;
    settings.mUserData = (uint64_t)entity;
    
    JPH::BodyID body_id = body_interface.CreateAndAddBody(settings, JPH::EActivation::Activate);
    return body_id;
}

JPH::BodyID PhysicsSystem::CreateConvexHull(entt::entity entity, const simd_float3& position, simd_quatf rotation, const std::vector<simd_float3>& vertices, JPH::EMotionType motionType, float restitution, float friction) {
    JPH::BodyInterface& body_interface = mPhysicsSystem->GetBodyInterface();
    
    std::vector<JPH::Vec3> joltVertices;
    joltVertices.reserve(vertices.size());
    for (const auto& v : vertices) {
        joltVertices.push_back(JPH::Vec3(v.x, v.y, v.z));
    }
    
    JPH::ConvexHullShapeSettings shape_settings(joltVertices.data(), (int)joltVertices.size());
    JPH::ShapeSettings::ShapeResult shape_result = shape_settings.Create();
    
    if (shape_result.HasError()) {
        std::cerr << "Jolt ConvexHull Error: " << shape_result.GetError().c_str() << std::endl;
        return JPH::BodyID();
    }
    
    JPH::ShapeRefC shape = shape_result.Get();
    JPH::ObjectLayer layer = (motionType == JPH::EMotionType::Static) ? Layers::NON_MOVING : Layers::MOVING;
    JPH::Quat jphRot(rotation.vector.x, rotation.vector.y, rotation.vector.z, rotation.vector.w);
    JPH::BodyCreationSettings settings(shape, JPH::RVec3(position.x, position.y, position.z), jphRot, motionType, layer);
    
    settings.mRestitution = restitution; 
    settings.mFriction = friction;
    settings.mUserData = (uint64_t)entity;
    
    JPH::BodyID body_id = body_interface.CreateAndAddBody(settings, JPH::EActivation::Activate);
    return body_id;
}

void PhysicsSystem::SetAllowedDOFs(JPH::BodyID bodyID, JPH::EAllowedDOFs dofs) {
    JPH::BodyLockWrite lock(mPhysicsSystem->GetBodyLockInterface(), bodyID);
    if (lock.Succeeded()) {
        JPH::Body &body = lock.GetBody();
        if (body.IsDynamic()) {
            JPH::MotionProperties *mp = body.GetMotionProperties();
            mp->SetMassProperties(dofs, body.GetShape()->GetMassProperties());
        }
    }
}

} // namespace Paloma
