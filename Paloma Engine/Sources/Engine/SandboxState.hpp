//
//  SandboxState.hpp
//  Paloma Engine
//
//  Created by Gemini CLI on 08.03.2026.
//

#pragma once
#include "GameState.hpp"
#include "Camera.hpp"
#include "FlyCamera.hpp"
#include "PhysicsSystem.hpp"
#include "Mesh.hpp"
#include <ozz/animation/runtime/skeleton.h>
#include <memory>
#include <atomic>

namespace Paloma {

/**
 * @brief Состояние "Песочница" — перенос текущего функционала движка.
 */
class SandboxState : public IGameState {
public:
    SandboxState() = default;
    virtual ~SandboxState() override = default;

    virtual void OnEnter() override;
    virtual void OnUpdate(float deltaTime) override;
    virtual void OnDrawUI() override;
    virtual void OnResize(float width, float height) override;
    virtual void OnExit() override;

private:
    void loadModels();
    void updateCameraLogic(float deltaTime);
    void buildJointMapping(Mesh *pMesh, const ozz::animation::Skeleton *pSkeleton);

    entt::registry _registry;
    PerspectiveCamera _camera;
    FlyCamera _flyCamera;
    
    std::unique_ptr<PhysicsSystem> _pPhysicsSystem;
    
    std::atomic<float> _loadingProgress{0.0f};
    bool _hasPreparedResources = false;
    bool _useSceneCamera = false;
    int _currentSceneCameraIndex = 0;
};

} // namespace Paloma
