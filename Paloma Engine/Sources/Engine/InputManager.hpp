#pragma once
//
//  InputManager.hpp
//  Paloma Engine
//
//  Created by Artem on 20.01.2026.
//
#include "simd/simd.h"
#include "unordered_set"

class InputManager {
public:
    static InputManager& shared();
    
    /**
     * @brief Обновляет состояние ввода. Должна вызываться один раз в начале кадра.
     */
    void update();
    
    // Keyboard state
    bool isKeyDown(uint16_t keyCode) const;
    bool isKeyPressed(uint16_t keyCode) const; // Только что нажата в этом кадре
    
    // Mouse state
    bool isMouseButtonDown(uint8_t button) const;
    bool isMouseButtonPressed(uint8_t button) const;
    simd_float2 getMouseDelta() const;
    simd_float2 getMousePosition() const { return _mousePosition; }
    void resetMouseDelta();
    
    // Called from NSEvent handlers
    void onKeyDown(uint16_t keyCode);
    void onKeyUp(uint16_t keyCode);
    void onMouseDown(uint8_t button);
    void onMouseUp(uint8_t button);
    void onMouseMoved(float deltaX, float deltaY);
    void onMousePositionChanged(float x, float y);
    
private:
    std::unordered_set<uint16_t> _pressedKeys;
    std::unordered_set<uint16_t> _previousKeys;
    std::unordered_set<uint8_t> _pressedMouseButtons;
    std::unordered_set<uint8_t> _previousMouseButtons;
    simd_float2 _mouseDelta = {0, 0};
    simd_float2 _mousePosition = {0, 0};
};
