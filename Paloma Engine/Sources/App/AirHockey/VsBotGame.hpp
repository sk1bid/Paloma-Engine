#pragma once
#include "GameState.hpp"
#include "Camera.hpp"
#include "Entity.hpp"

namespace Paloma {

/**
 * @brief Состояние прототипа Аэрохоккея.
 */
class VsBotGame : public IGameState {
public:
    VsBotGame(bool botVsBot = false) : _isBotVsBot(botVsBot) {}
    virtual ~VsBotGame() override = default;

    virtual void OnEnter() override;
    virtual void OnUpdate(float deltaTime) override;
    virtual void OnDrawUI() override;
    virtual void OnResize(float width, float height) override;
    virtual void OnExit() override;

    void SetBotVsBot(bool botVsBot) { _isBotVsBot = botVsBot; }
    void ResetMatch();
    void SetUIVisible(bool visible) { _uiVisible = visible; }

private:
    void buildArena();
    void resetPuck(bool playerScored);
    void updateAI(Paloma::Entity& paddle, float deltaTime, bool isTopBot);

    Entity _paddle;
    Entity _opponentPaddle;
    Entity _puck;

    PerspectiveCamera _camera;
    simd_float3 _cameraTarget = {0, 0, 0};
    simd_float2 _virtualMousePos = {0, 0};
    
    int _playerScore = 0;
    int _opponentScore = 0;
    float _puckTimer = 0.0f; // Таймер перед сбросом шайбы
    float _stuckTimer = 0.0f; // Таймер застоя шайбы
    bool _isPuckInPlay = true;
    bool _wasMouseCaptured = false;
    bool _lastGoalByPlayer = true; // Кто забил последний гол (для спавна)

    // Параметры для настройки в реальном времени
    float _puckRestitution = 1.0f;
    float _borderRestitution = 1.0f;
    float _tableFriction = 0.01f;
    float _paddleRestitution = 0.8f;
    float _aiReactionSpeed = 14.0f;
    float _maxPuckSpeed = 25.0f; // Максимальная скорость шайбы

    // Настройки ИИ (Уровни сложности)
    struct AIParams {
        float maxSpeed;        // Максимальная скорость движения биты
        float acceleration;    // Ускорение (насколько резко бот реагирует)
        float defenseZ;        // Линия защиты
        float attackZ;         // Линия атаки (насколько далеко бот выезжает вперед)
        float errorMargin;     // Разброс (ошибка) в предсказании
        float hitPower;        // Сила удара (насколько "сквозь" шайбу бьет бот)
        float decisionRate;    // Как часто ИИ обновляет цель (в секундах)
    };
    
    // Параметры для текущих ботов: нормальная человеческая скорость (40) и ускорение (6)
    AIParams _botParams = { 40.0f, 6.0f, -8.5f, -2.0f, 0.2f, 1.5f, 0.1f };
    AIParams _bottomBotParams = { 40.0f, 6.0f, 8.5f, 2.0f, 0.2f, 1.5f, 0.1f };

    // Внутреннее состояние ИИ
    struct AIState {
        float timeSinceLastDecision = 0.0f;
        float currentError = 0.0f;
    };
    AIState _botState;
    AIState _bottomBotState;

    void updateAI(Paloma::Entity& paddle, AIState& state, const AIParams& params, float deltaTime, bool isTopBot);

    // Профилирование
    float _logicTime = 0.0f;
    float _physicsTime = 0.0f;
    float _renderTime = 0.0f;

    bool _hasPreparedResources = false;
    bool _isBotVsBot = false;
    bool _uiVisible = true;
};

} // namespace Paloma
