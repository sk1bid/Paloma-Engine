//
//  InputManager.cpp
//  Paloma Engine
//
//  Created by Artem on 20.01.2026.
//


#include "InputManager.hpp"

InputManager& InputManager::shared() {
    static InputManager instance;
    return instance;
}

void InputManager::update() {
    _previousKeys = _pressedKeys;
    _previousMouseButtons = _pressedMouseButtons;
}

bool InputManager::isKeyDown(uint16_t keyCode) const {
    return _pressedKeys.find(keyCode) != _pressedKeys.end();
}

bool InputManager::isKeyPressed(uint16_t keyCode) const {
    bool isDown = _pressedKeys.find(keyCode) != _pressedKeys.end();
    bool wasDown = _previousKeys.find(keyCode) != _previousKeys.end();
    return isDown && !wasDown;
}

bool InputManager::isMouseButtonDown(uint8_t button) const {
    return _pressedMouseButtons.find(button) != _pressedMouseButtons.end();
}

bool InputManager::isMouseButtonPressed(uint8_t button) const {
    bool isDown = _pressedMouseButtons.find(button) != _pressedMouseButtons.end();
    bool wasDown = _previousMouseButtons.find(button) != _previousMouseButtons.end();
    return isDown && !wasDown;
}

simd_float2 InputManager::getMouseDelta() const {
    return _mouseDelta;
}

void InputManager::resetMouseDelta() {
    _mouseDelta = {0, 0};
}

void InputManager::onKeyDown(uint16_t keyCode) {
    _pressedKeys.insert(keyCode);
}

void InputManager::onKeyUp(uint16_t keyCode) {
    _pressedKeys.erase(keyCode);
}

void InputManager::onMouseDown(uint8_t button) {
    _pressedMouseButtons.insert(button);
}

void InputManager::onMouseUp(uint8_t button) {
    _pressedMouseButtons.erase(button);
}

void InputManager::onMouseMoved(float deltaX, float deltaY) {
    _mouseDelta.x += deltaX;
    _mouseDelta.y += deltaY;
}

void InputManager::onMousePositionChanged(float x, float y) {
    _mousePosition.x = x;
    _mousePosition.y = y;
}
