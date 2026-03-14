//
//  StateManager.hpp
//  Paloma Engine
//
//  Created by Gemini CLI on 08.03.2026.
//

#pragma once
#include "GameState.hpp"
#include <memory>
#include <mutex>

namespace Paloma {

/**
 * @brief Менеджер состояний игры.
 * Управляет переходами между состояниями и транслирует системные события.
 */
class StateManager {
public:
    static StateManager& Get() {
        static StateManager instance;
        return instance;
    }

    /**
     * @brief Устанавливает новое состояние. 
     * Смена произойдет безопасно в начале следующего кадра.
     */
    void SwitchState(std::unique_ptr<IGameState> newState);

    /**
     * @brief Обновляет текущее состояние.
     */
    void Update(float deltaTime);

    /**
     * @brief Отрисовывает UI текущего состояния.
     */
    void DrawUI();

    /**
     * @brief Оповещает состояние об изменении размера окна.
     */
    void Resize(float width, float height);

    /**
     * @brief Проверяет, есть ли активное состояние.
     */
    bool HasActiveState() const { return _currentState != nullptr; }

private:
    StateManager() = default;
    ~StateManager();

    void PerformSwitch();

    std::unique_ptr<IGameState> _currentState;
    std::unique_ptr<IGameState> _nextState;
    std::mutex _switchMutex;
};

} // namespace Paloma
