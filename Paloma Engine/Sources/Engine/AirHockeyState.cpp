#include "AirHockeyState.hpp"
#include "World.hpp"
#include "ResourceManager.hpp"
#include "Application.hpp"
#include "Input.hpp"
#include "imgui.h"
#include <iostream>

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

    World::Get().SetEnvironment(getPath("kloppenheim_06_4k", "hdr"), 1.0f);

    buildArena();

    _camera.position = {0, 12.4f, 17.5f};
    _camera.fieldOfViewDegrees = 60.0f;
    _camera.nearZ = 0.1f;
    _camera.farZ = 100.0f;
    _cameraTarget = {0, 0, 0};

    _hasPreparedResources = true;
    pRenderer->setResourcesReady(true);
    pRenderer->setLoadingProgress(1.0f);
}

void AirHockeyState::buildArena() {
    auto tableMat = ResourceManager::Get().CreateMaterialPBR({0.9f, 0.9f, 0.9f}, 0.1f, 0.1f, "Table");
    auto borderMat = ResourceManager::Get().CreateMaterialPBR({0.2f, 0.2f, 0.8f}, 0.5f, 0.0f, "Border");
    auto puckMat = ResourceManager::Get().CreateMaterialPBR({0.1f, 0.1f, 0.1f}, 0.3f, 0.0f, "Puck");
    auto paddleMat = ResourceManager::Get().CreateMaterialPBR({0.8f, 0.1f, 0.1f}, 0.5f, 0.0f, "Paddle");
    auto opponentMat = ResourceManager::Get().CreateMaterialPBR({0.1f, 0.8f, 0.1f}, 0.5f, 0.0f, "Opponent");

    // Стол
    auto table = World::Get().SpawnCube({0, -0.5f, 0}, {10, 1, 20}, "Table");
    table.SetMaterial(tableMat);
    table.AddPhysicsBox({5.0f, 0.5f, 10.0f}, JPH::EMotionType::Static, 0.1f, _tableFriction);

    // Бортики (ОСТАВЛЯЕМ КАК БЫЛИ)
    auto borderL = World::Get().SpawnCube({-5.25f, 0.5f, 0}, {0.5f, 1.0f, 20.0f}, "BorderL");
    borderL.SetMaterial(borderMat);
    borderL.AddPhysicsBox({0.25f, 0.5f, 10.0f}, JPH::EMotionType::Static, _borderRestitution, 0.0f); 
    
    auto borderR = World::Get().SpawnCube({5.25f, 0.5f, 0}, {0.5f, 1.0f, 20.0f}, "BorderR");
    borderR.SetMaterial(borderMat);
    borderR.AddPhysicsBox({0.25f, 0.5f, 10.0f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);

    auto borderTL = World::Get().SpawnCube({-3.75f, 0.5f, -10.25f}, {3.5f, 1.0f, 0.5f}, "BorderTL");
    borderTL.SetMaterial(borderMat);
    borderTL.AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);
    auto borderTR = World::Get().SpawnCube({3.75f, 0.5f, -10.25f}, {3.5f, 1.0f, 0.5f}, "BorderTR");
    borderTR.SetMaterial(borderMat);
    borderTR.AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);

    auto borderBL = World::Get().SpawnCube({-3.75f, 0.5f, 10.25f}, {3.5f, 1.0f, 0.5f}, "BorderBL");
    borderBL.SetMaterial(borderMat);
    borderBL.AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);
    auto borderBR = World::Get().SpawnCube({3.75f, 0.5f, 10.25f}, {3.5f, 1.0f, 0.5f}, "BorderBR");
    borderBR.SetMaterial(borderMat);
    borderBR.AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);

    // ШАЙБА (Цилиндр, спавн сразу на земле Y=0.5)
    _puck = World::Get().SpawnCylinder({0, 0.5f, 5.0f}, 0.4f, 0.4f, 0.2f, 32, "Puck");
    _puck.SetMaterial(puckMat);
    _puck.AddPhysicsCylinder(0.4f, 0.2f, JPH::EMotionType::Dynamic, _puckRestitution, 0.0f); 

    // БИТЫ
    _paddle = World::Get().SpawnCylinder({0, 0.5f, 7.5f}, 0.6f, 0.6f, 0.4f, 32, "Paddle");
    _paddle.SetMaterial(paddleMat);
    _paddle.AddPhysicsCylinder(0.6f, 0.4f, JPH::EMotionType::Kinematic, _paddleRestitution, 0.1f);

    _opponentPaddle = World::Get().SpawnCylinder({0, 0.5f, -7.5f}, 0.6f, 0.6f, 0.4f, 32, "OpponentPaddle");
    _opponentPaddle.SetMaterial(opponentMat);
    _opponentPaddle.AddPhysicsCylinder(0.6f, 0.4f, JPH::EMotionType::Kinematic, _paddleRestitution, 0.1f);
}

void AirHockeyState::resetPuck(bool playerScored) {
    _isPuckInPlay = true;
    _puckTimer = 0.0f;
    // Спавн прямо перед битой
    simd_float3 spawnPos = {0, 0.5f, playerScored ? -5.0f : 5.0f};
    _puck.SetPosition(spawnPos);
    
    if (_puck.Has<RigidBodyComponent>()) {
        auto& rb = _puck.Get<RigidBodyComponent>();
        auto& bi = World::Get().GetPhysics().GetBodyInterface();
        bi.SetLinearAndAngularVelocity(rb.bodyID, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        bi.SetPosition(rb.bodyID, JPH::RVec3(spawnPos.x, 0.5f, spawnPos.z), JPH::EActivation::Activate);
    }
}

void AirHockeyState::OnUpdate(float deltaTime) {
    if (!_hasPreparedResources) return;

    bool isCaptured = Input::IsMouseCaptured();
    CGSize logicalSize = Application::Get().GetRenderer()->getLogicalSize();
    simd_float2 screenSize = {(float)logicalSize.width, (float)logicalSize.height};

    if (_puck.Has<RigidBodyComponent>()) {
        auto& rb = _puck.Get<RigidBodyComponent>();
        auto& bi = World::Get().GetPhysics().GetBodyInterface();
        bi.SetRestitution(rb.bodyID, _puckRestitution);
        
        // КРИТИЧНО: Запрещаем движение по Y, чтобы шайба не прыгала и не переваливалась
        JPH::RVec3 pos = bi.GetPosition(rb.bodyID);
        if (std::abs(pos.GetY() - 0.5f) > 0.01f) {
            bi.SetPosition(rb.bodyID, JPH::RVec3(pos.GetX(), 0.5f, pos.GetZ()), JPH::EActivation::Activate);
        }
        
        JPH::Vec3 velocity = bi.GetLinearVelocity(rb.bodyID);
        if (std::abs(velocity.GetY()) > 0.001f) {
            bi.SetLinearVelocity(rb.bodyID, JPH::Vec3(velocity.GetX(), 0.0f, velocity.GetZ()));
        }
    }

    if (isCaptured && !_wasMouseCaptured) {
        simd_float3 paddlePos = _paddle.Get<TransformComponent>().position;
        matrix_float4x4 projection = _camera.projectionMatrix((float)logicalSize.width / (float)logicalSize.height);
        matrix_float4x4 view = _camera.viewMatrix();
        matrix_float4x4 viewProj = matrix_multiply(projection, view);
        simd_float4 posClip = matrix_multiply(viewProj, (simd_float4){paddlePos.x, paddlePos.y, paddlePos.z, 1.0f});
        if (std::abs(posClip.w) > 0.0001f) {
            simd_float2 ndc = {posClip.x / posClip.w, posClip.y / posClip.w};
            _virtualMousePos.x = (ndc.x * 0.5f + 0.5f) * screenSize.x;
            _virtualMousePos.y = (1.0f - (ndc.y * 0.5f + 0.5f)) * screenSize.y;
        }
    }
    _wasMouseCaptured = isCaptured;

    if (Input::IsKeyPressed(Key::Escape)) Input::SetMouseCaptured(false);

    if (isCaptured) {
        simd_float2 delta = Input::GetMouseDelta();
        _virtualMousePos.x += delta.x; _virtualMousePos.y += delta.y;
        _virtualMousePos.x = std::clamp(_virtualMousePos.x, 0.0f, screenSize.x);
        _virtualMousePos.y = std::clamp(_virtualMousePos.y, 0.0f, screenSize.y);

        simd_float3 rayOrigin, rayDir;
        _camera.getScreenToWorldRay(_virtualMousePos, screenSize, rayOrigin, rayDir);
        if (std::abs(rayDir.y) > 0.0001f) {
            float t = (0.5f - rayOrigin.y) / rayDir.y;
            if (t > 0) {
                simd_float3 intersectPoint = rayOrigin + t * rayDir;
                intersectPoint.x = std::clamp(intersectPoint.x, -4.4f, 4.4f);
                intersectPoint.z = std::clamp(intersectPoint.z, 1.0f, 9.4f);
                intersectPoint.y = 0.5f;
                _paddle.SetPosition(intersectPoint);
            }
        }
    } else {
        _virtualMousePos = Input::GetMousePosition();
    }

    if (_isPuckInPlay) {
        auto puckPos = _puck.Get<TransformComponent>().position;
        auto oppPos = _opponentPaddle.Get<TransformComponent>().position;
        bool isPuckOnAiSide = (puckPos.z < 0.0f);
        float rSpeed = isPuckOnAiSide ? _aiReactionSpeed : _aiReactionSpeed * 0.5f;
        auto& pRb = _puck.Get<RigidBodyComponent>();
        auto pVel = World::Get().GetPhysics().GetBodyInterface().GetLinearVelocity(pRb.bodyID);
        bool isStat = (std::abs(pVel.GetX()) + std::abs(pVel.GetZ())) < 0.2f;
        float aiSpeed = rSpeed * deltaTime;
        oppPos.x += std::clamp((float)puckPos.x - oppPos.x, -aiSpeed, aiSpeed);
        float tZ = -8.5f; 
        if (isPuckOnAiSide) tZ = isStat ? (float)puckPos.z : std::clamp((float)puckPos.z - 1.2f, -9.4f, -4.0f);
        oppPos.z += std::clamp(tZ - (float)oppPos.z, -aiSpeed * 0.8f, aiSpeed * 0.8f);
        oppPos.x = std::clamp((float)oppPos.x, -4.4f, 4.4f);
        oppPos.z = std::clamp((float)oppPos.z, -9.4f, -0.5f); 
        _opponentPaddle.SetPosition(oppPos);
    }

    if (_isPuckInPlay) {
        auto puckPos = _puck.Get<TransformComponent>().position;
        if (puckPos.z < -10.5f) { _playerScore++; _isPuckInPlay = false; }
        else if (puckPos.z > 10.5f) { _opponentScore++; _isPuckInPlay = false; }
    } else {
        _puckTimer += deltaTime;
        if (_puckTimer > 2.0f) resetPuck(_puck.Get<TransformComponent>().position.z < 0);
    }

    World::Get().Update(deltaTime);
    Input::ResetMouseDelta();
    _camera.setTransform(simd_inverse(matrix_look_at_right_hand(_camera.position, _cameraTarget, (simd_float3){0,1,0})));
    CameraData camData;
    camData.viewMatrix = _camera.viewMatrix(); camData.position = _camera.position;
    camData.fov = _camera.fieldOfViewDegrees; camData.nearZ = _camera.nearZ; camData.farZ = _camera.farZ;
    World::Get().SetMainCamera(&camData);
    World::Get().Render(Application::Get().GetRenderer());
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
    ImGui::End();

    ImGui::Begin("Physics Settings");
    ImGui::SliderFloat("Puck Bounciness", &_puckRestitution, 0.0f, 2.0f);
    ImGui::SliderFloat("Paddle Bounciness", &_paddleRestitution, 0.0f, 2.0f);
    ImGui::SliderFloat("Border Bounciness", &_borderRestitution, 0.0f, 2.0f);
    ImGui::SliderFloat("Table Friction", &_tableFriction, 0.0f, 0.1f);
    ImGui::SliderFloat("AI Speed", &_aiReactionSpeed, 5.0f, 40.0f);
    ImGui::End();
}

void AirHockeyState::OnResize(float width, float height) {}
void AirHockeyState::OnExit() { _hasPreparedResources = false; }

} // namespace Paloma
