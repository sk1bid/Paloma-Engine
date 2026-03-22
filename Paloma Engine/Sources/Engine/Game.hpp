//
//  Game.hpp
//  Paloma Engine
//

#pragma once
#include <string>

namespace Paloma {

/**
 * @brief Базовый класс для любой игры на движке Paloma.
 * Скрывает низкоуровневую инициализацию окна и графического API.
 * Пользователь должен унаследоваться от этого класса и реализовать виртуальные методы.
 */
class Game {
public:
    Game() = default;
    virtual ~Game() = default;

    /**
     * @brief Вызывается один раз перед запуском основного цикла.
     * Идеальное место для загрузки ресурсов и создания начальных сущностей.
     */
    virtual void OnStart() {}

    /**
     * @brief Вызывается каждый кадр.
     * @param deltaTime Время, прошедшее с предыдущего кадра в секундах.
     */
    virtual void OnUpdate(float deltaTime) {}

    /**
     * @brief Вызывается каждый кадр для отрисовки пользовательского интерфейса (ImGui).
     */
    virtual void OnDrawUI() {}

    /**
     * @brief Вызывается при изменении размеров окна.
     */
    virtual void OnResize(float width, float height) {}

    /**
     * @brief Главная точка входа. Запускает движок и игровой цикл.
     * Эта функция берет на себя владение указателем game.
     * @param game Указатель на инстанс игры (например, new MyGame()).
     * @param title Заголовок окна.
     * @param width Стартовая ширина окна.
     * @param height Стартовая высота окна.
     */
    static int Run(Game* game, const std::string& title = "Paloma Engine Game", int width = 1024, int height = 768);
};

} // namespace Paloma
