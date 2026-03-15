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
    _pPhysicsSystem = std::make_unique<PhysicsSystem>();
    _pPhysicsSystem->Init();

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

    World::Get().Spawn(getPath("DamagedHelmet", "glb"), simd_make_float3(8, 0, 0), simd_make_float3(1, 1, 1), "Helmet_");
    _loadingProgress = 0.9f; pRenderer->setLoadingProgress(0.9f);

    // 3. Настройка камер и финализация (временно имитируем готовность после запуска асинхронных задач)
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

    updateCameraLogic(deltaTime);

    // 1. Обновляем игровой мир и системы
    World::Get().Update(deltaTime);
    _pPhysicsSystem->Update(deltaTime, World::Get().GetRegistry());
    
    // --- Формирование DrawList (Новая архитектура) ---
    DrawList drawList;
    auto* pRenderer = Application::Get().GetRenderer();
    auto& registry = World::Get().GetRegistry();

    // 2. Рассчитываем суммарное количество суставов для скиннинга в этом кадре
    size_t totalNeededJoints = 0;
    auto animView = registry.view<AnimatorComponent, SkeletonComponent, MeshComponent, WorldTransformComponent>();
    for (auto [entity, animator, skeleton, meshComp, worldTrans] : animView.each()) {
        auto* mesh = ResourceManager::Get().GetMesh(meshComp.mesh);
        if (mesh && !mesh->jointRemapping.empty()) {
            totalNeededJoints += mesh->jointRemapping.size();
        }
    }

    // 3. Получаем доступ к буферу скиннинга
    simd_float4x4* gpuMatrices = (simd_float4x4*)pRenderer->lockSkinningBuffer(totalNeededJoints);
    uint32_t currentGlobalJointOffset = 0;

    // 4. Собираем меши для отрисовки
    auto renderView = World::Get().GetRegistry().view<MeshComponent, WorldTransformComponent>();
    matrix_float4x4 viewMatrix = _camera.viewMatrix();

    for (auto [entity, meshComp, worldTrans] : renderView.each()) {
        auto* mesh = ResourceManager::Get().GetMesh(meshComp.mesh);
        if (!mesh) continue;

        simd_float4 localPos = {worldTrans.world.columns[3].x,
                               worldTrans.world.columns[3].y,
                               worldTrans.world.columns[3].z, 1.0f};
        simd_float4 modelViewPos4 = matrix_multiply(viewMatrix, localPos);
        simd_float3 modelViewPos = {modelViewPos4.x, modelViewPos4.y, modelViewPos4.z};

        bool hasSkinning = World::Get().GetRegistry().all_of<AnimatorComponent, SkeletonComponent>(entity) && !mesh->jointRemapping.empty();
        uint32_t entityJointOffset = 0;

        // Если у объекта есть анимация — рассчитываем её прямо сейчас
        if (hasSkinning && !mesh->jointRemapping.empty() && gpuMatrices) {
            auto& animator = World::Get().GetRegistry().get<AnimatorComponent>(entity);
            const auto& animatedMatrices = animator.player.getJointMatrices();
            
            entityJointOffset = currentGlobalJointOffset;
            for (uint32_t i = 0; i < mesh->jointRemapping.size(); i++) {
                int ozzIdx = mesh->jointRemapping[i];
                if (ozzIdx != -1) {
                    gpuMatrices[entityJointOffset + i] = simd_mul(animatedMatrices[ozzIdx], mesh->inverseBindMatrices[i]);
                } else {
                    gpuMatrices[entityJointOffset + i] = mesh->inverseBindMatrices[i];
                }
            }
            currentGlobalJointOffset += (uint32_t)mesh->jointRemapping.size();
        }

        for (const auto& submesh : mesh->submeshes) {
            RenderCommand cmd;
            cmd.pMesh = mesh;
            cmd.materialIndex = submesh.materialIndex;
            
            cmd.vertexBufferAddress = mesh->vertexBuffers[0].pBuffer->gpuAddress();
            cmd.indexBufferAddress = submesh.indexBuffer.pBuffer->gpuAddress();
            
            auto matHandle = mesh->materials[submesh.materialIndex];
            auto* pMaterial = ResourceManager::Get().GetMaterial(matHandle);
            if (pMaterial) {
                cmd.materialBufferAddress = pMaterial->bufferView.gpuAddress();
                // Данные для сортировки
                cmd.sortOrder = pMaterial->relativeSortOrder();
                cmd.alphaMode = (uint32_t)pMaterial->alphaMode;
            }
            
            cmd.indexCount = (uint32_t)submesh.indexCount;
            cmd.indexOffset = (uint32_t)submesh.indexBuffer.offset;
            cmd.indexType = submesh.indexType;
            cmd.primitiveType = submesh.primitiveType;
            
            cmd.viewDepth = modelViewPos.z;

            cmd.worldMatrix = worldTrans.world;
            cmd.hasSkinning = hasSkinning;
            cmd.skinningBufferOffset = entityJointOffset;
            
            drawList.AddCommand(cmd);
        }
    }

    // 5. Собираем свет из метаданных ECS
    auto& meta = World::Get().GetRegistry().ctx().get<SceneMetadata>();
    for (const auto& light : meta.lights) {
        drawList.AddLight(light);
    }

    // 6. Синхронизируем камеру (с поддержкой камер из ECS, как в оригинале)
    matrix_float4x4 finalViewMatrix = _camera.viewMatrix();
    float finalFov = _camera.fieldOfViewDegrees;
    float finalNear = _camera.nearZ;
    float finalFar = _camera.farZ;
    simd_float3 finalCameraPos = _camera.position;

    if (_useSceneCamera) {
        auto cameraView = World::Get().GetRegistry().view<CameraComponent, WorldTransformComponent>();
        int counter = 0;
        for (auto entity : cameraView) {
            if (counter == _currentSceneCameraIndex) {
                auto &cc = cameraView.get<CameraComponent>(entity);
                auto &wt = cameraView.get<WorldTransformComponent>(entity);
                finalViewMatrix = simd_inverse(wt.world);
                finalFov = cc.fov;
                finalNear = cc.nearZ;
                finalFar = cc.farZ;
                finalCameraPos = { wt.world.columns[3].x, wt.world.columns[3].y, wt.world.columns[3].z };
                break;
            }
            counter++;
        }
    }
    
    // --- Настройка IBL (Окружения) ---
    CameraData camData;
    camData.viewMatrix = finalViewMatrix;
    camData.position = finalCameraPos;
    camData.fov = finalFov;
    camData.nearZ = finalNear;
    camData.farZ = finalFar;
    drawList.SetCameraData(camData);

    if (meta.environment.IsValid()) {
        auto* ibl = ResourceManager::Get().GetEnvironment(meta.environment);
        if (ibl) {
            EnvironmentData envData;
            envData.isValid = true;
            envData.diffuseTexture = ibl->diffuseCubeTexture->gpuResourceID();
            envData.specularTexture = ibl->specularCubeTexture->gpuResourceID();
            envData.lookupTexture = ibl->scaleAndBiasLookupTexture->gpuResourceID();
            envData.intensity = ibl->intensity;
            envData.specularMipLevelCount = ibl->specularMipLevelCount;
            envData.readyEvent = ibl->readyEvent.get();
            drawList.SetEnvironmentData(envData);
        }
    }

    pRenderer->submit(drawList);
}

void SandboxState::updateCameraLogic(float deltaTime) {
    InputManager& input = InputManager::shared();
    static bool spaceWasPressed = false;
    static bool leftWasPressed = false;
    static bool rightWasPressed = false;
    
    bool spaceIsPressed = input.isKeyPressed(49);
    bool leftIsPressed = input.isKeyPressed(123);
    bool rightIsPressed = input.isKeyPressed(124);

    if (spaceIsPressed && !spaceWasPressed) {
        _useSceneCamera = !_useSceneCamera;
    }
    
    if (_useSceneCamera) {
        auto cameraView = World::Get().GetRegistry().view<CameraComponent>();
        int cameraCount = (int)cameraView.size();
        if (cameraCount > 0) {
            if (leftIsPressed && !leftWasPressed) _currentSceneCameraIndex = (_currentSceneCameraIndex - 1 + cameraCount) % cameraCount;
            if (rightIsPressed && !rightWasPressed) _currentSceneCameraIndex = (_currentSceneCameraIndex + 1) % cameraCount;
            
            auto multiView = World::Get().GetRegistry().view<CameraComponent, WorldTransformComponent>();
            int counter = 0;
            for (auto entity : multiView) {
                if (counter == _currentSceneCameraIndex) {
                    auto &wt = multiView.get<WorldTransformComponent>(entity);
                    _camera.setTransform(wt.world);
                    break;
                }
                counter++;
            }
        }
    }

    spaceWasPressed = spaceIsPressed;
    leftWasPressed = leftIsPressed;
    rightWasPressed = rightIsPressed;

    _flyCamera.update(deltaTime, input);
    input.resetMouseDelta();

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
    }

    if (ImGui::CollapsingHeader("Scene Hierarchy", ImGuiTreeNodeFlags_DefaultOpen)) {
        static entt::entity selected = entt::null;

        if (ImGui::BeginChild("Hierarchy", ImVec2(0, 200), true)) {
            auto view = World::Get().GetRegistry().view<NameComponent>();
            for (auto entity : view) {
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
                if (animator->pAnimation) {
                    ImGui::Text("Current: %s", animator->pAnimation->name());
                    ImGui::Text("Time: %.2f / %.2f", animator->player.getCurrentTime(), animator->player.getDuration());
                }
            }
        }
    }
    ImGui::End();
}

void SandboxState::OnResize(float width, float height) {}

void SandboxState::OnExit() {
}

void SandboxState::buildJointMapping(Mesh *pMesh, const ozz::animation::Skeleton *pSkeleton) {
    if (!pMesh || !pSkeleton) return;
    pMesh->jointRemapping.clear();
    pMesh->jointRemapping.resize(pMesh->jointNames.size(), -1);
    for (size_t i = 0; i < pMesh->jointNames.size(); ++i) {
        for (int j = 0; j < pSkeleton->num_joints(); ++j) {
            if (pMesh->jointNames[i] == pSkeleton->joint_names()[j]) {
                pMesh->jointRemapping[i] = j;
                break;
            }
        }
    }
}

} // namespace Paloma
