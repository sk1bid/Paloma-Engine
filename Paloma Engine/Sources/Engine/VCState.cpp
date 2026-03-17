#include "VCState.hpp"
#include "Application.hpp"
#include "GLTFLoader.hpp"
#include "Systems.hpp"
#include "InputManager.hpp"
#include "imgui.h"
#include "Foundation/Foundation.hpp"
#include "QuartzCore/QuartzCore.hpp"
#include "Components.hpp"
#include "ResourceManager.hpp"
#include "World.hpp"
#include "Input.hpp"
#include <iostream>

#include <chrono>

namespace Paloma {

void VCState::OnEnter() {
    _pPhysicsSystem = std::make_unique<PhysicsSystem>();
    _pPhysicsSystem->Init();
    loadModels();
}

void VCState::loadModels() {
    auto* pRenderer = Application::Get().GetRenderer();
    auto* pBundle = NS::Bundle::mainBundle();

    auto getPath = [&](const char* name, const char* ext) -> std::string {
        auto* pathNS = pBundle->pathForResource(NS::String::string(name, NS::UTF8StringEncoding),
                                                NS::String::string(ext, NS::UTF8StringEncoding));
        return pathNS ? pathNS->utf8String() : "";
    };

    World::Get().SetEnvironment(getPath("kloppenheim_06_4k", "hdr"));

    // Загружаем только Viking City
    World::Get().Spawn(getPath("VC", "glb"), {0,0,0}, {1,1,1}, "VC_");

    _camera.nearZ = 0.01f;
    _camera.farZ = 2000.0f; // VC довольно большой
    _flyCamera.lookAt({0, 0, 0});

    _hasPreparedResources = true;
    pRenderer->setResourcesReady(true);
    pRenderer->setLoadingProgress(1.0f);
}

void VCState::OnUpdate(float deltaTime) {
    if (!_hasPreparedResources) return;

    static auto start = std::chrono::high_resolution_clock::now();
    static float maxDelta = 0;
    static int frames = 0;
    maxDelta = std::max(maxDelta, deltaTime);
    frames++;

    auto now = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed = now - start;
    
    if (elapsed.count() > 1.0) {
        std::cout << "[VC Performance] FPS: " << frames 
                  << " | Avg: " << (1000.0f / frames) << "ms" 
                  << " | Max: " << (maxDelta * 1000.0f) << "ms" << std::endl;
        start = now;
        frames = 0;
        maxDelta = 0;
    }

    updateCameraLogic(deltaTime);

    World::Get().Update(deltaTime);
    _pPhysicsSystem->Update(deltaTime, World::Get().GetRegistry());

    // Мы всегда передаем данные из нашей _camera. 
    // В методе updateCameraLogic мы либо управляем ей вручную, 
    // либо копируем в неё трансформ из анимированной камеры ECS.
    CameraData camData;
    camData.viewMatrix = _camera.viewMatrix();
    camData.position = _camera.position;
    camData.fov = _camera.fieldOfViewDegrees;
    camData.nearZ = _camera.nearZ;
    camData.farZ = _camera.farZ;
    World::Get().SetMainCamera(&camData);

    World::Get().Render(Application::Get().GetRenderer());
}

void VCState::updateCameraLogic(float deltaTime) {
    if (Input::IsKeyPressed(Key::Space)) _useSceneCamera = !_useSceneCamera;
    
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
                    break;
                }
                counter++;
            }
        }
    }

    _flyCamera.update(deltaTime, InputManager::shared());
    Input::ResetMouseDelta();

    if (!_useSceneCamera) {
        _camera.setTransform(simd_inverse(_flyCamera.viewMatrix()));
    }
}

void VCState::OnDrawUI() {
    ImGui::Begin("Viking City Debug");
    ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
    ImGui::Checkbox("Use Animated Cameras", &_useSceneCamera);
    
    if (_useSceneCamera) {
        auto cameraView = World::Get().GetRegistry().view<NameComponent, CameraComponent>();
        ImGui::Text("Active Camera Index: %d", _currentSceneCameraIndex);
        if (ImGui::BeginChild("Cameras", ImVec2(0, 100), true)) {
            int i = 0;
            for (auto entity : cameraView) {
                auto& name = cameraView.get<NameComponent>(entity).name;
                if (ImGui::Selectable(name.c_str(), _currentSceneCameraIndex == i)) _currentSceneCameraIndex = i;
                i++;
            }
            ImGui::EndChild();
        }
    }
    ImGui::End();
}

void VCState::OnResize(float width, float height) {}
void VCState::OnExit() {
    _hasPreparedResources = false;
}

} // namespace Paloma
