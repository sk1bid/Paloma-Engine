//
//  StateManager.cpp
//  Paloma Engine
//
//  Created by Gemini CLI on 08.03.2026.
//

#include "StateManager.hpp"

namespace Paloma {

StateManager::~StateManager() {
    if (_currentState) {
        _currentState->OnExit();
    }
}

void StateManager::SwitchState(std::unique_ptr<IGameState> newState) {
    std::lock_guard<std::mutex> lock(_switchMutex);
    _nextState = std::move(newState);
}

void StateManager::PerformSwitch() {
    std::unique_ptr<IGameState> pendingState;
    {
        std::lock_guard<std::mutex> lock(_switchMutex);
        if (!_nextState) return;
        pendingState = std::move(_nextState);
    }

    if (_currentState) {
        _currentState->OnExit();
    }

    _currentState = std::move(pendingState);
    
    if (_currentState) {
        _currentState->OnEnter();
    }
}

void StateManager::Update(float deltaTime) {
    // Безопасная смена состояния перед обновлением логики
    PerformSwitch();

    if (_currentState) {
        _currentState->OnUpdate(deltaTime);
    }
}

void StateManager::DrawUI() {
    if (_currentState) {
        _currentState->OnDrawUI();
    }
}

void StateManager::Resize(float width, float height) {
    if (_currentState) {
        _currentState->OnResize(width, height);
    }
}

} // namespace Paloma
