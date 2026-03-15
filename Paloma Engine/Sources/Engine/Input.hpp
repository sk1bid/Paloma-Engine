#pragma once
#include <simd/simd.h>
#include <cstdint>
#include "InputManager.hpp"

namespace Paloma {

// Коды клавиш (macOS Virtual Key Codes)
enum class Key : uint16_t {
    Space = 49,
    Enter = 36,
    Escape = 53,
    
    W = 13,
    A = 0,
    S = 1,
    D = 2,
    Q = 12,
    E = 14,
    
    Left = 123,
    Right = 124,
    Down = 125,
    Up = 126,
    
    LeftShift = 56,
    LeftControl = 59,
    LeftAlt = 58,
    LeftCommand = 55
};

/**
 * @brief Input — статический API для работы с вводом (Raylib style).
 */
class Input {
public:
    /**
     * @brief Проверяет, зажата ли клавиша в данный момент.
     */
    static bool IsKeyDown(Key key) {
        return InputManager::shared().isKeyDown((uint16_t)key);
    }

    /**
     * @brief Проверяет, была ли клавиша нажата именно в этом кадре.
     */
    static bool IsKeyPressed(Key key) {
        return InputManager::shared().isKeyPressed((uint16_t)key);
    }

    /**
     * @brief Проверяет, была ли клавиша отпущена.
     */
    static bool IsKeyUp(Key key) {
        return !IsKeyDown(key);
    }

    /**
     * @brief Возвращает смещение мыши с предыдущего кадра.
     */
    static simd_float2 GetMouseDelta() {
        return InputManager::shared().getMouseDelta();
    }

    /**
     * @brief Сбрасывает дельту мыши (обычно вызывается движком в конце кадра).
     */
    static void ResetMouseDelta() {
        InputManager::shared().resetMouseDelta();
    }
};

} // namespace Paloma
