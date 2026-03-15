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
 * @brief Состояние для теста модели Viking City (VC.glb).
 * Фокусируется на анимации камер и иерархии нод.
 */
class VCState : public IGameState {
public:
    VCState() = default;
    virtual ~VCState() override = default;

    virtual void OnEnter() override;
    virtual void OnUpdate(float deltaTime) override;
    virtual void OnDrawUI() override;
    virtual void OnResize(float width, float height) override;
    virtual void OnExit() override;

private:
    void loadModels();
    void updateCameraLogic(float deltaTime);

    PerspectiveCamera _camera;
    FlyCamera _flyCamera;
    
    std::unique_ptr<PhysicsSystem> _pPhysicsSystem;
    
    std::atomic<float> _loadingProgress{0.0f};
    bool _hasPreparedResources = false;
    bool _useSceneCamera = true;
    int _currentSceneCameraIndex = 0;
};

} // namespace Paloma
