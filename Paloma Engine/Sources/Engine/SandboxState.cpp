//
//  SandboxState.cpp
//  Paloma Engine
//
//  Created by Gemini CLI on 08.03.2026.
//

#include "SandboxState.hpp"
#include "Application.hpp"
#include "GLTFLoader.hpp"
#include "ImageBasedLight.hpp"
#include "Systems.hpp"
#include "InputManager.hpp"
#include "imgui.h"
#include "Foundation/Foundation.hpp"
#include "Components.hpp"
#include "ResourceManager.hpp"
#include "Mesh.hpp"
#include "Material.hpp"
#include "World.hpp"
#include "Input.hpp"
#include "Debug.hpp"
#include <iostream>
#include <chrono>

namespace Paloma {

struct Timer {
    std::chrono::high_resolution_clock::time_point start;
    Timer() { start = std::chrono::high_resolution_clock::now(); }
    double elapsedMs() {
        auto now = std::chrono::high_resolution_clock::now();
        return std::chrono::duration<double, std::milli>(now - start).count();
    }
};

void SandboxState::OnEnter() {
    loadModels();
}

void SandboxState::loadModels() {
    auto* pRenderer = Application::Get().GetRenderer();
    auto* pBundle = NS::Bundle::mainBundle();

    auto getPath = [&](const char* name, const char* ext) -> std::string {
        auto* pathNS = pBundle->pathForResource(NS::String::string(name, NS::UTF8StringEncoding),
                                                NS::String::string(ext, NS::UTF8StringEncoding));
        return pathNS ? pathNS->utf8String() : "";
    };

    // 1. Устанавливаем окружение (как в Raylib)
    World::Get().SetEnvironment(getPath("kloppenheim_06_4k", "hdr"));

    // 2. Спавним модели с правильными координатами и масштабом (один-в-один как в бэкапе)
    World::Get().Spawn(getPath("bird", "glb"), simd_make_float3(-8, 0, 0), simd_make_float3(1, 1, 1), "Bird_");
    _loadingProgress = 0.2f; pRenderer->setLoadingProgress(0.2f);

    World::Get().Spawn(getPath("CesiumMan", "glb"), simd_make_float3(-4, 0, 0), simd_make_float3(1, 1, 1), "Cesium_");
    _loadingProgress = 0.4f; pRenderer->setLoadingProgress(0.4f);

    World::Get().Spawn(getPath("ham", "glb"), simd_make_float3(0, 0, 0), simd_make_float3(5, 5, 5), "Ham_");
    _loadingProgress = 0.6f; pRenderer->setLoadingProgress(0.6f);

    World::Get().Spawn(getPath("drummer", "glb"), simd_make_float3(4, 0, 0), simd_make_float3(5, 5, 5), "Drummer_");
    _loadingProgress = 0.8f; pRenderer->setLoadingProgress(0.8f);

    World::Get().Spawn(getPath("DamagedHelmet", "glb"), simd_make_float3(8, 10, 0), simd_make_float3(1, 1, 1), "Helmet_")
        .AddPhysicsSphere(0.7f, JPH::EMotionType::Dynamic, 0.5f, 0.5f);
    _loadingProgress = 0.9f; pRenderer->setLoadingProgress(0.9f);

    // Тест процедурных примитивов и ФИЗИКИ
    auto redHandle = ResourceManager::Get().CreateMaterialPBR({1.0f, 0.1f, 0.1f}, 0.8f, 0.0f, "RedPlastic");
    auto blueHandle = ResourceManager::Get().CreateMaterialPBR({0.1f, 0.3f, 1.0f}, 0.1f, 0.8f, "BlueMetal");
    auto floorHandle = ResourceManager::Get().CreateMaterialPBR({0.1f, 0.5f, 0.2f}, 0.9f, 0.0f, "GreenFloor");

    // Создаем пол (статичный куб)
    World::Get().SpawnCube(simd_make_float3(0, -2, 0), simd_make_float3(20, 1, 20), "Floor")
        .SetMaterial(floorHandle)
        .AddPhysicsBox(simd_make_float3(10, 0.5f, 10), JPH::EMotionType::Static);

    // Создаем склон (горку)
    World::Get().SpawnCube(simd_make_float3(0, 5, 0), simd_make_float3(10, 1, 10), "Ramp")
        .SetMaterial(floorHandle)
        .SetRotation(simd_quaternion(M_PI_4 / 2.0f, simd_make_float3(0, 0, 1))) // Наклон ~22.5 градуса
        .AddPhysicsBox(simd_make_float3(5, 0.5f, 5), JPH::EMotionType::Static);

    // Создаем падающий куб (будет падать на склон и вращаться)
    World::Get().SpawnCube(simd_make_float3(2, 15, 0), simd_make_float3(1.5f, 1.5f, 1.5f), "FallingCube")
        .SetMaterial(redHandle)
        .AddPhysicsBox(simd_make_float3(0.75f, 0.75f, 0.75f), JPH::EMotionType::Dynamic, 0.6f, 0.5f)
        .AddScript([](Entity self, float dt) {
            // Тестовый скрипт: немного подталкиваем куб вверх, чтобы он дольше падал
            if (self.Has<RigidBodyComponent>()) {
                auto& rb = self.Get<RigidBodyComponent>();
                World::Get().GetPhysics().GetBodyInterface().AddForce(rb.bodyID, JPH::Vec3(0, 100.0f, 0));
            }
        });

    // Создаем падающую сферу (будет скатываться)
    World::Get().SpawnSphere(simd_make_float3(4, 20, 0), 1.0f, "FallingSphere")
        .SetMaterial(blueHandle)
        .AddPhysicsSphere(1.0f, JPH::EMotionType::Dynamic, 0.8f, 0.2f);

    // 3. Настройка камер и финализация
    _camera.position = {0, 2, 20};
    _camera.nearZ = 0.01f;
    _camera.farZ = 500.0f;
    _flyCamera.lookAt({0, 0, 0});

    _hasPreparedResources = true;
    pRenderer->setResourcesReady(true);
    pRenderer->setLoadingProgress(1.0f);
}

void SandboxState::OnUpdate(float deltaTime) {
    if (!_hasPreparedResources) return;

    // 1. Обновляем логику камер (переключение, полет)
    updateCameraLogic(deltaTime);

    // 2. Обновляем игровой мир (анимации, физика, трансформации)
    World::Get().Update(deltaTime);

    // 3. Настройка активной камеры
    if (!_useSceneCamera) {
        // Используем FlyCamera (ручной режим)
        CameraData camData;
        camData.viewMatrix = _camera.viewMatrix();
        camData.position = _camera.position;
        camData.fov = _camera.fieldOfViewDegrees;
        camData.nearZ = _camera.nearZ;
        camData.farZ = _camera.farZ;
        World::Get().SetMainCamera(&camData);
    } else {
        // Сбрасываем ручную настройку, чтобы World использовал _activeCameraEntity
        World::Get().SetMainCamera(nullptr);
    }

    // Рисуем координатные оси для теста Debug Gizmos
    Paloma::Debug::DrawLine({0, 0.1f, 0}, {5, 0.1f, 0}, {1, 0, 0, 1}); // X - Красная
    Paloma::Debug::DrawLine({0, 0.1f, 0}, {0, 5.1f, 0}, {0, 1, 0, 1}); // Y - Зеленая
    Paloma::Debug::DrawLine({0, 0.1f, 0}, {0, 0.1f, 5}, {0, 0, 1, 1}); // Z - Синяя

    // 4. Отрисовка всего мира одним вызовом
    World::Get().Render(Application::Get().GetRenderer());
}

void SandboxState::updateCameraLogic(float deltaTime) {
    // 0. Управление курсором (Esc / Left Click)
    if (Input::IsKeyPressed(Key::Escape)) {
        Input::SetMouseCaptured(false);
    }
    if (Input::IsMouseButtonPressed(0) && !ImGui::GetIO().WantCaptureMouse) {
        Input::SetMouseCaptured(true);
    }

    // 1. Переключение камер (Space)
    if (Input::IsKeyPressed(Key::Space)) {
        _useSceneCamera = !_useSceneCamera;
    }
    
    // 2. Управление камерами из ECS (Left/Right)
    if (_useSceneCamera) {
        auto cameraView = World::Get().GetRegistry().view<CameraComponent>();
        int cameraCount = (int)cameraView.size();
        if (cameraCount > 0) {
            if (Input::IsKeyPressed(Key::Left)) _currentSceneCameraIndex = (_currentSceneCameraIndex - 1 + cameraCount) % cameraCount;
            if (Input::IsKeyPressed(Key::Right)) _currentSceneCameraIndex = (_currentSceneCameraIndex + 1) % cameraCount;
            
            auto multiView = World::Get().GetRegistry().view<CameraComponent, WorldTransformComponent>();
            int counter = 0;
            for (auto entity : multiView) {
                if (counter == _currentSceneCameraIndex) {
                    auto &wt = multiView.get<WorldTransformComponent>(entity);
                    _camera.setTransform(wt.world);
                    World::Get().SetActiveCamera(Entity(entity, &World::Get().GetRegistry()));
                    break;
                }
                counter++;
            }
        }
    }

    // 3. Обновление FlyCamera
    _flyCamera.update(deltaTime, InputManager::shared());
    Input::ResetMouseDelta();

    if (!_useSceneCamera) {
        matrix_float4x4 viewMatrix = _flyCamera.viewMatrix();
        _camera.setTransform(simd_inverse(viewMatrix));
    }
}

void SandboxState::OnDrawUI() {
    ImGui::Begin("Paloma Engine Debug");

    if (ImGui::CollapsingHeader("Performance", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Frame Time: %.3f ms", 1000.0f / ImGui::GetIO().Framerate);
    }

    if (ImGui::CollapsingHeader("Renderer Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Use Scene Camera", &_useSceneCamera);
        
        bool wireframe = World::Get().IsWireframeEnabled();
        if (ImGui::Checkbox("Wireframe Mode", &wireframe)) {
            World::Get().SetWireframe(wireframe);
        }

        bool physicsDebug = World::Get().IsPhysicsDebugEnabled();
        if (ImGui::Checkbox("Physics Debug", &physicsDebug)) {
            World::Get().SetPhysicsDebug(physicsDebug);
        }
    }

    if (ImGui::CollapsingHeader("Scene Hierarchy", ImGuiTreeNodeFlags_DefaultOpen)) {
        static entt::entity selected = entt::null;

        if (ImGui::BeginChild("Hierarchy", ImVec2(0, 200), true)) {
            auto view = World::Get().GetRegistry().view<NameComponent, HierarchyComponent>();
            for (auto entity : view) {
                auto& hierarchy = view.get<HierarchyComponent>(entity);
                if (hierarchy.parent != entt::null) continue; // Показываем только корни (без родителя)

                auto &name = view.get<NameComponent>(entity).name;
                bool isSelected = (selected == entity);
                ImGui::PushID((int)entity);
                if (ImGui::Selectable(name.c_str(), isSelected)) selected = entity;
                ImGui::PopID();
            }
            ImGui::EndChild();
        }

        if (selected != entt::null && World::Get().GetRegistry().valid(selected)) {
            ImGui::Separator();
            ImGui::Text("Inspector");
            if (auto* nameComp = World::Get().GetRegistry().try_get<NameComponent>(selected)) ImGui::Text("Name: %s", nameComp->name.c_str());

            if (auto* transform = World::Get().GetRegistry().try_get<TransformComponent>(selected)) {
                float pos[3] = { transform->position.x, transform->position.y, transform->position.z };
                if (ImGui::DragFloat3("Position", pos, 0.1f)) { transform->position = { pos[0], pos[1], pos[2] }; transform->isDirty = true; }
                float sc[3] = { transform->scale.x, transform->scale.y, transform->scale.z };
                if (ImGui::DragFloat3("Scale", sc, 0.1f)) { transform->scale = { sc[0], sc[1], sc[2] }; transform->isDirty = true; }
            }

            if (auto* animator = World::Get().GetRegistry().try_get<AnimatorComponent>(selected)) {
                ImGui::Separator();
                ImGui::Text("Animation");
                if (auto* pAnim = ResourceManager::Get().GetAnimation(animator->animation)) {
                    ImGui::Text("Current: %s", pAnim->name());
                    ImGui::Text("Time: %.2f / %.2f", animator->player.getCurrentTime(), animator->player.getDuration());
                }
            }
        }
    }
    ImGui::End();
}

void SandboxState::OnResize(float width, float height) {}

void SandboxState::OnExit() {
    // 1. Говорим рендереру и миру остановиться
    _hasPreparedResources = false;
    
    // Мы намеренно НЕ вызываем World::Get().Clear() при выходе из приложения.
    // ОС сама освободит всю память мгновенно. Это предотвращает краш в EnTT fast_mod.
}

} // namespace Paloma
