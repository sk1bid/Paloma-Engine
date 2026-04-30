//
//  GameState.hpp
//  Paloma Engine
//
//  Created by Gemini CLI on 08.03.2026.
//

#pragma once

namespace Paloma {

/**
 * @brief Базовый интерфейс для любого состояния игры (Меню, Геймплей, Настройки).
 * Обеспечивает жизненный цикл состояния и отделение логики от рендеринга.
 */
class IGameState {
public:
    virtual ~IGameState() = default;

    /**
     * @brief Вызывается один раз при активации состояния.
     * Здесь загружаются ресурсы (меши, текстуры) и инициализируется физика.
     */
    virtual void OnEnter() = 0;

    /**
     * @brief Основной цикл логики.
     * @param deltaTime Время, прошедшее с прошлого кадра (в секундах).
     */
    virtual void OnUpdate(float deltaTime) = 0;

    /**
     * @brief Отрисовка интерфейса через ImGui.
     * Вызывается каждый кадр после рендеринга 3D сцены.
     */
    virtual void OnDrawUI() = 0;

    /**
     * @brief Обработка изменения размера окна.
     */
    virtual void OnResize(float width, float height) = 0;

    /**
     * @brief Вызывается перед удалением состояния.
     * Здесь происходит выгрузка ресурсов и очистка памяти.
     */
    virtual void OnExit() = 0;

    /**
     * @brief Управляет видимостью игрового UI (например, счета).
     */
    virtual void SetUIVisible(bool visible) {}
};

} // namespace Paloma
