#pragma once
#include "GameState.hpp"
#include "Camera.hpp"
#include "Entity.hpp"

namespace Paloma {

/**
 * @brief Состояние прототипа Аэрохоккея.
 */
class AirHockeyState : public IGameState {
public:
    AirHockeyState() = default;
    virtual ~AirHockeyState() override = default;

    virtual void OnEnter() override;
    virtual void OnUpdate(float deltaTime) override;
    virtual void OnDrawUI() override;
    virtual void OnResize(float width, float height) override;
    virtual void OnExit() override;

private:
    void buildArena();
    void resetPuck(bool playerScored);

    Entity _paddle;
    Entity _opponentPaddle;
    Entity _puck;

    PerspectiveCamera _camera;
    simd_float3 _cameraTarget = {0, 0, 0};
    simd_float2 _virtualMousePos = {0, 0};
    
    int _playerScore = 0;
    int _opponentScore = 0;
    float _puckTimer = 0.0f; // Таймер перед сбросом шайбы
    bool _isPuckInPlay = true;
    bool _wasMouseCaptured = false;

    // Параметры для настройки в реальном времени
    float _puckRestitution = 1.0f;
    float _borderRestitution = 1.0f;
    float _tableFriction = 0.01f;
    float _paddleRestitution = 0.8f;
    float _aiReactionSpeed = 14.0f;

    bool _hasPreparedResources = false;
};

} // namespace Paloma
