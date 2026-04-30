#pragma once
#include "GameState.hpp"
#include "Camera.hpp"
#include "Entity.hpp"
#include "NetworkManager.hpp"

namespace Paloma {

class NetworkGame : public IGameState {
public:
    NetworkGame() = default;
    virtual ~NetworkGame() override;

    virtual void OnEnter() override;
    virtual void OnUpdate(float deltaTime) override;
    virtual void OnDrawUI() override;
    virtual void OnResize(float width, float height) override;
    virtual void OnExit() override;
    virtual void SetUIVisible(bool visible) override;

    // Специфичные для Аэрохоккея методы
    void resetPuck(bool playerScored);

private:
    void buildArena();
    void syncNetwork();

    Entity _paddle;
    Entity _opponentPaddle;
    Entity _puck;

    PerspectiveCamera _camera;
    simd_float3 _cameraTarget = {0, 0, 0};
    simd_float2 _virtualMousePos = {0, 0};
    bool _wasMouseCaptured = false;
    
    // Состояние игры
    int _playerScore = 0;
    int _opponentScore = 0;
    bool _isMaster = false;
    bool _hasPreparedResources = false;
    bool _uiVisible = true;

    // Физика и логика шайбы
    bool _isPuckInPlay = true;
    float _puckTimer = 0.0f;
    float _stuckTimer = 0.0f;
    bool _lastGoalByPlayer = false;

    // Параметры геймплея (как в VsBotGame)
    float _maxPuckSpeed = 35.0f;
    float _puckRestitution = 1.0f;
    float _paddleRestitution = 0.1f;
    float _borderRestitution = 1.0f;
    float _tableFriction = 0.0f;

    // Профилирование
    float _logicTime = 0.0f;
    float _physicsTime = 0.0f;
    float _renderTime = 0.0f;

    // Чат
    char _chatInput[128] = "";
    int _p2pChatSock = -1;
    int _p2pListenSock = -1;
    void setupP2PChat();
};

} // namespace Paloma
