#include "AirHockeyState.hpp"
#include "World.hpp"
#include "ResourceManager.hpp"
#include "Application.hpp"
#include "Input.hpp"
#include "imgui.h"
#include <iostream>
#include <algorithm>
#include <chrono>

struct Timer {
    std::chrono::high_resolution_clock::time_point start;
    Timer() { start = std::chrono::high_resolution_clock::now(); }
    double elapsedMs() {
        auto now = std::chrono::high_resolution_clock::now();
        return std::chrono::duration<double, std::milli>(now - start).count();
    }
};

namespace Paloma {

void AirHockeyState::OnEnter() {
    auto* pRenderer = Application::Get().GetRenderer();
    auto* pBundle = NS::Bundle::mainBundle();

    Input::SetMouseCaptured(false);
    
    CGSize logicalSize = pRenderer->getLogicalSize();
    _virtualMousePos = {(float)logicalSize.width / 2.0f, (float)logicalSize.height / 2.0f};

    auto getPath = [&](const char* name, const char* ext) -> std::string {
        auto* pathNS = pBundle->pathForResource(NS::String::string(name, NS::UTF8StringEncoding),
                                                NS::String::string(ext, NS::UTF8StringEncoding));
        return pathNS ? pathNS->utf8String() : "";
    };

    World::Get().SetEnvironment(getPath("kloppenheim_06_4k", "hdr"), 1.0f, [this, pRenderer]() {
        _hasPreparedResources = true;
        pRenderer->setResourcesReady(true);
        pRenderer->setLoadingProgress(1.0f);
        resetPuck(false);
    });

    buildArena();

    // Регистрация контактов (можно оставить для звуков в будущем)
    World::Get().GetPhysics().SetContactCallback([this](entt::entity e1, entt::entity e2) {
        // Здесь можно добавить звуки ударов
    });

    _camera.position = {0, 12.4f, 17.5f};
    _camera.fieldOfViewDegrees = 60.0f;
    _camera.nearZ = 0.1f;
    _camera.farZ = 100.0f;
    _cameraTarget = {0, 0, 0};
}

void AirHockeyState::buildArena() {
    auto tableMat = ResourceManager::Get().CreateMaterialPBR({0.9f, 0.9f, 0.9f}, 0.1f, 0.1f, "Table");
    auto borderMat = ResourceManager::Get().CreateMaterialPBR({0.2f, 0.2f, 0.8f}, 0.5f, 0.0f, "Border");
    auto puckMat = ResourceManager::Get().CreateMaterialPBR({0.1f, 0.1f, 0.1f}, 0.3f, 0.0f, "Puck");
    auto paddleMat = ResourceManager::Get().CreateMaterialPBR({0.8f, 0.1f, 0.1f}, 0.5f, 0.0f, "Paddle");
    auto opponentMat = ResourceManager::Get().CreateMaterialPBR({0.1f, 0.8f, 0.1f}, 0.5f, 0.0f, "Opponent");

    // Стол
    World::Get().SpawnCube({0, -0.5f, 0}, {10, 1, 20}, "Table")
        .SetMaterial(tableMat)
        .AddPhysicsBox({5.0f, 0.5f, 10.0f}, JPH::EMotionType::Static, 0.1f, _tableFriction);

    // Бортики (Возвращаем оригинальные изящные размеры)
    World::Get().SpawnCube({-5.25f, 0.5f, 0}, {0.5f, 1.0f, 20.0f}, "BorderL")
        .SetMaterial(borderMat).AddPhysicsBox({0.25f, 0.5f, 10.0f}, JPH::EMotionType::Static, _borderRestitution, 0.0f); 
    
    World::Get().SpawnCube({5.25f, 0.5f, 0}, {0.5f, 1.0f, 20.0f}, "BorderR")
        .SetMaterial(borderMat).AddPhysicsBox({0.25f, 0.5f, 10.0f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);

    World::Get().SpawnCube({-3.75f, 0.5f, -10.25f}, {3.5f, 1.0f, 0.5f}, "BorderTL")
        .SetMaterial(borderMat).AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);
    World::Get().SpawnCube({3.75f, 0.5f, -10.25f}, {3.5f, 1.0f, 0.5f}, "BorderTR")
        .SetMaterial(borderMat).AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);

    World::Get().SpawnCube({-3.75f, 0.5f, 10.25f}, {3.5f, 1.0f, 0.5f}, "BorderBL")
        .SetMaterial(borderMat).AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);
    World::Get().SpawnCube({3.75f, 0.5f, 10.25f}, {3.5f, 1.0f, 0.5f}, "BorderBR")
        .SetMaterial(borderMat).AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);

    // ШАЙБА
    _puck = World::Get().SpawnCylinder({0, 0.1f, 0.0f}, 0.4f, 0.4f, 0.2f, 32, "Puck")
        .SetMaterial(puckMat)
        .AddPhysicsCylinder(0.4f, 0.2f, JPH::EMotionType::Dynamic, _puckRestitution, 0.0f)
        .SetAllowedDOFs(true, false, true, false, false, false) // Только Translation X/Z. НИКАКИХ прыжков и вращений.
        .SetMotionQuality(true); // ВКЛЮЧАЕМ CCD (Continuous Collision Detection) для предотвращения вылета за границы!

    // БИТЫ
    _paddle = World::Get().SpawnCylinder({0, 0.2f, 7.5f}, 0.6f, 0.6f, 0.4f, 32, "Paddle")
        .SetMaterial(paddleMat)
        .AddPhysicsCylinder(0.6f, 1.0f, JPH::EMotionType::Kinematic, _paddleRestitution, 0.1f) // Высота физики 1.0 вместо 0.4
        .SetAllowedDOFs(true, false, true, false, false, false)
        .SetMotionQuality(true); // ВКЛЮЧАЕМ CCD для биты игрока

    _opponentPaddle = World::Get().SpawnCylinder({0, 0.2f, -7.5f}, 0.6f, 0.6f, 0.4f, 32, "OpponentPaddle")
        .SetMaterial(opponentMat)
        .AddPhysicsCylinder(0.6f, 1.0f, JPH::EMotionType::Kinematic, _paddleRestitution, 0.1f) // Высота физики 1.0 вместо 0.4
        .SetAllowedDOFs(true, false, true, false, false, false)
        .SetMotionQuality(true); // ВКЛЮЧАЕМ CCD для биты бота
}

void AirHockeyState::resetPuck(bool playerScored) {
    _isPuckInPlay = true;
    _puckTimer = 0.0f;
    
    // Останавливаем биты
    _paddle.SetLinearVelocity({0, 0, 0});
    _opponentPaddle.SetLinearVelocity({0, 0, 0});

    // Спавн шайбы (чуть дальше от бит, чтобы не было коллизии в первом кадре)
    simd_float3 spawnPos = {0, 0.1f, playerScored ? -4.0f : 4.0f};
    _puck.SetPosition(spawnPos);
    
    if (_puck.Has<RigidBodyComponent>()) {
        auto& rb = _puck.Get<RigidBodyComponent>();
        auto& bi = World::Get().GetPhysics().GetBodyInterface();
        bi.SetLinearAndAngularVelocity(rb.bodyID, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        bi.SetPosition(rb.bodyID, JPH::RVec3(spawnPos.x, 0.1f, spawnPos.z), JPH::EActivation::Activate);
        bi.ActivateBody(rb.bodyID); // Принудительная активация
    }
}

void AirHockeyState::OnUpdate(float deltaTime) {
    if (!_hasPreparedResources) return;

    Timer logicTimer;

    if (_isPuckInPlay) {
        simd_float3 puckPos = _puck.GetPosition();
        
        // ОГРАНИЧЕНИЕ СКОРОСТИ ШАЙБЫ (Реализм + Стабильность физики)
        if (_puck.Has<RigidBodyComponent>()) {
            auto& rb = _puck.Get<RigidBodyComponent>();
            auto& bi = World::Get().GetPhysics().GetBodyInterface();
            JPH::Vec3 velocity = bi.GetLinearVelocity(rb.bodyID);
            float maxPuckVel = _maxPuckSpeed; 
            float speedSq = velocity.LengthSq();
            if (speedSq > maxPuckVel * maxPuckVel) {
                bi.SetLinearVelocity(rb.bodyID, velocity.Normalized() * maxPuckVel);
            }
        }

        // Гол игрока (шайба за улетела за ворота ИИ)
        if (puckPos.z < -10.4f) {
            _playerScore++;
            _isPuckInPlay = false;
            _puckTimer = 0.0f;
            _lastGoalByPlayer = true;
            // Убираем шайбу "под стол", чтобы она исчезла
            _puck.SetPosition({0, -5.0f, 0});
            if (_puck.Has<RigidBodyComponent>()) {
                World::Get().GetPhysics().GetBodyInterface().SetPosition(_puck.Get<RigidBodyComponent>().bodyID, JPH::RVec3(0, -5.0f, 0), JPH::EActivation::DontActivate);
                World::Get().GetPhysics().GetBodyInterface().SetLinearAndAngularVelocity(_puck.Get<RigidBodyComponent>().bodyID, JPH::Vec3::sZero(), JPH::Vec3::sZero());
            }
        } 
        // Гол ИИ (шайба улетела за ворота игрока)
        else if (puckPos.z > 10.4f) {
            _opponentScore++;
            _isPuckInPlay = false;
            _puckTimer = 0.0f;
            _lastGoalByPlayer = false;
            _puck.SetPosition({0, -5.0f, 0});
            if (_puck.Has<RigidBodyComponent>()) {
                World::Get().GetPhysics().GetBodyInterface().SetPosition(_puck.Get<RigidBodyComponent>().bodyID, JPH::RVec3(0, -5.0f, 0), JPH::EActivation::DontActivate);
                World::Get().GetPhysics().GetBodyInterface().SetLinearAndAngularVelocity(_puck.Get<RigidBodyComponent>().bodyID, JPH::Vec3::sZero(), JPH::Vec3::sZero());
            }
        }
    }

    if (!_isPuckInPlay) {
        _puckTimer += deltaTime;
        if (_puckTimer > 2.0f) {
            resetPuck(_lastGoalByPlayer);
        }
    }

    if (Input::IsKeyPressed(Key::Escape)) Input::SetMouseCaptured(false);
    
    bool isCaptured = Input::IsMouseCaptured();
    CGSize logicalSize = Application::Get().GetRenderer()->getLogicalSize();
    simd_float2 screenSize = {(float)logicalSize.width, (float)logicalSize.height};

    // Обновляем параметры физики из UI
    if (_puck.Has<RigidBodyComponent>()) {
        auto& rb = _puck.Get<RigidBodyComponent>();
        World::Get().GetPhysics().GetBodyInterface().SetRestitution(rb.bodyID, _puckRestitution);
    }

    // СИНХРОНИЗАЦИЯ: При захвате мыши приклеиваем виртуальный курсор к бите
    if (isCaptured && !_wasMouseCaptured) {
        simd_float3 paddlePos = _paddle.GetPosition();
        matrix_float4x4 projection = _camera.projectionMatrix((float)logicalSize.width / (float)logicalSize.height);
        matrix_float4x4 view = _camera.viewMatrix();
        matrix_float4x4 viewProj = matrix_multiply(projection, view);
        simd_float4 posClip = matrix_multiply(viewProj, (simd_float4){paddlePos.x, paddlePos.y, paddlePos.z, 1.0f});
        if (std::abs(posClip.w) > 0.0001f) {
            simd_float2 ndc = {posClip.x / posClip.w, posClip.y / posClip.w};
            _virtualMousePos.x = (ndc.x * 0.5f + 0.5f) * screenSize.x;
            _virtualMousePos.y = (1.0f - (ndc.y * 0.5f + 0.5f)) * screenSize.y;
            Input::ResetMouseDelta();
        }
    }
    
    // ПРИ ВЫХОДЕ ИЗ ЗАХВАТА: Останавливаем биту
    if (!isCaptured && _wasMouseCaptured) {
        _paddle.SetLinearVelocity({0, 0, 0});
    }

    _wasMouseCaptured = isCaptured;

    // Управление битой (только если мышь захвачена)
    if (isCaptured) {
        simd_float2 delta = Input::GetMouseDelta();
        _virtualMousePos.x += delta.x; 
        _virtualMousePos.y += delta.y;
        _virtualMousePos.x = std::clamp(_virtualMousePos.x, 0.0f, screenSize.x);
        _virtualMousePos.y = std::clamp(_virtualMousePos.y, 0.0f, screenSize.y);

        simd_float3 rayOrigin, rayDir;
        _camera.getScreenToWorldRay(_virtualMousePos, screenSize, rayOrigin, rayDir);
        
        if (std::abs(rayDir.y) > 0.0001f) {
            // Пересечение с плоскостью y = 0.2 (центр биты)
            float t = (0.2f - rayOrigin.y) / rayDir.y;
            if (t > 0) {
                simd_float3 targetPos = rayOrigin + t * rayDir;
                targetPos.x = std::clamp(targetPos.x, -4.4f, 4.4f);
                targetPos.z = std::clamp(targetPos.z, 1.0f, 9.4f);
                targetPos.y = 0.2f;
                
                simd_float3 currentPos = _paddle.GetPosition();
                if (deltaTime > 0.0001f) {
                    simd_float3 velocity = (targetPos - currentPos) / deltaTime;
                    
                    float maxVel = 150.0f;
                    float speedSq = velocity.x * velocity.x + velocity.z * velocity.z;
                    if (speedSq > maxVel * maxVel) {
                        velocity = (velocity / std::sqrt(speedSq)) * maxVel;
                    }
                    _paddle.SetLinearVelocity(velocity);
                }
            }
        }
    } else {
        // Если захвата нет, гарантируем, что бита стоит
        _paddle.SetLinearVelocity({0, 0, 0});
    }

    if (_isPuckInPlay) {
        auto puckPos = _puck.GetPosition();
        auto oppPos = _opponentPaddle.GetPosition();
        
        auto& pRb = _puck.Get<RigidBodyComponent>();
        auto& bi = World::Get().GetPhysics().GetBodyInterface();
        JPH::Vec3 pVel = bi.GetLinearVelocity(pRb.bodyID);
        
        bool isPuckOnAiSide = (puckPos.z < 0.0f);
        bool isPuckApproaching = (pVel.GetZ() < -0.1f);
        
        float targetX = 0.0f; 
        float targetZ = -8.5f; 
        
        if (isPuckOnAiSide) {
            if (isPuckApproaching) {
                // ПРЕДСКАЗАНИЕ: Где будет шайба?
                float timeToImpact = std::abs((puckPos.z - oppPos.z) / (pVel.GetZ() - 0.001f));
                targetX = puckPos.x + pVel.GetX() * std::min(timeToImpact, 0.5f);
                targetZ = std::clamp((float)puckPos.z - 0.5f, -9.0f, -6.0f);
            } else {
                targetX = puckPos.x;
                if (puckPos.z < -6.0f) targetZ = puckPos.z;
            }
        } else {
            targetX = puckPos.x * 0.5f; 
            targetZ = -8.8f;
        }

        float aiSpeed = _aiReactionSpeed * deltaTime;
        simd_float3 finalTarget = oppPos;
        finalTarget.x += std::clamp(targetX - (float)oppPos.x, -aiSpeed, aiSpeed);
        finalTarget.z += std::clamp(targetZ - (float)oppPos.z, -aiSpeed, aiSpeed);
        
        finalTarget.x = std::clamp(finalTarget.x, -4.3f, 4.3f);
        finalTarget.z = std::clamp(finalTarget.z, -9.3f, -0.5f);
        finalTarget.y = 0.2f;

        if (deltaTime > 0.0001f) {
            simd_float3 aiVelocity = (finalTarget - oppPos) / deltaTime;
            float maxAiVel = 120.0f;
            float aiSpeedSq = aiVelocity.x * aiVelocity.x + aiVelocity.z * aiVelocity.z;
            if (aiSpeedSq > maxAiVel * maxAiVel) {
                aiVelocity = (aiVelocity / std::sqrt(aiSpeedSq)) * maxAiVel;
            }
            _opponentPaddle.SetLinearVelocity(aiVelocity);
        }
    } else {
        // Если шайба не в игре (гол), останавливаем бота, иначе он улетит по инерции
        _opponentPaddle.SetLinearVelocity({0, 0, 0});
    }
    _logicTime = (float)logicTimer.elapsedMs();

    Timer physTimer;
    World::Get().Update(deltaTime);
    _physicsTime = (float)physTimer.elapsedMs();

    Input::ResetMouseDelta();
    _camera.setTransform(simd_inverse(matrix_look_at_right_hand(_camera.position, _cameraTarget, (simd_float3){0,1,0})));
    CameraData camData;
    camData.viewMatrix = _camera.viewMatrix(); camData.position = _camera.position;
    camData.fov = _camera.fieldOfViewDegrees; camData.nearZ = _camera.nearZ; camData.farZ = _camera.farZ;
    World::Get().SetMainCamera(&camData);

    Timer renderTimer;
    World::Get().Render(Application::Get().GetRenderer());
    _renderTime = (float)renderTimer.elapsedMs();
}

void AirHockeyState::OnDrawUI() {
    ImGui::SetNextWindowPos({10, 10}, ImGuiCond_Always);
    ImGui::Begin("Score", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);
    ImGui::SetWindowFontScale(2.5f);
    ImGui::TextColored({0, 1, 0, 1}, "P: %d", _playerScore);
    ImGui::TextColored({1, 0, 0, 1}, "O: %d", _opponentScore);
    ImGui::End();

    ImGui::Begin("Air Hockey Settings");
    if (ImGui::Button("Reset Game")) { _playerScore = 0; _opponentScore = 0; resetPuck(true); }
    ImGui::SameLine();
    if (ImGui::Button(Input::IsMouseCaptured() ? "Release Mouse (Esc)" : "Capture Mouse")) Input::SetMouseCaptured(!Input::IsMouseCaptured());
    
    if (ImGui::CollapsingHeader("Profiling", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("Logic:   %.3f ms", _logicTime);
        ImGui::Text("Physics: %.3f ms", _physicsTime);
        ImGui::Text("Render:  %.3f ms", _renderTime);
        ImGui::Text("FPS:     %.1f", ImGui::GetIO().Framerate);
    }

    bool physDebug = World::Get().IsPhysicsDebugEnabled();
    if (ImGui::Checkbox("Physics Debug", &physDebug)) {
        World::Get().SetPhysicsDebug(physDebug);
    }

    ImGui::Separator();
    ImGui::DragFloat3("Camera Pos", (float*)&_camera.position, 0.1f);
    ImGui::DragFloat3("Camera Target", (float*)&_cameraTarget, 0.1f);
    
    ImGui::End();

    ImGui::Begin("Physics Settings");
    ImGui::SliderFloat("Max Puck Speed", &_maxPuckSpeed, 5.0f, 50.0f);
    ImGui::SliderFloat("Puck Bounciness", &_puckRestitution, 0.0f, 2.0f);
    ImGui::SliderFloat("Paddle Bounciness", &_paddleRestitution, 0.0f, 2.0f);
    ImGui::SliderFloat("Border Bounciness", &_borderRestitution, 0.0f, 2.0f);
    ImGui::SliderFloat("Table Friction", &_tableFriction, 0.0f, 0.1f);
    ImGui::SliderFloat("AI Speed", &_aiReactionSpeed, 5.0f, 40.0f);
    ImGui::End();
}

void AirHockeyState::OnResize(float width, float height) {}
void AirHockeyState::OnExit() { 
    _hasPreparedResources = false; 
    World::Get().GetPhysics().SetContactCallback(nullptr);
}

} // namespace Paloma