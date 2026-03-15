#pragma once
#include <entt.hpp>
#include <string>
#include <functional>
#include <memory>
#include "Entity.hpp"
#include "Handle.hpp"

namespace Paloma {

/**
 * @brief World — высокоуровневый API для управления игровым миром (Raylib style).
 * Скрывает детали реализации ECS и предоставляет удобные методы для спавна и настройки.
 */
class World {
public:
    static World& Get() {
        static World instance;
        return instance;
    }

    // --- Управление Сущностями (Spawn API) ---
    
    /**
     * @brief Спавнит модель из файла и возвращает объект Entity.
     */
    Entity Spawn(const std::string& modelPath, simd_float3 position = {0,0,0}, simd_float3 scale = {1,1,1}, const std::string& name = "");
    
    /**
     * @brief Создает пустую сущность.
     */
    Entity CreateEntity(const std::string& name = "");

    // --- Окружение и Свет ---
    
    /**
     * @brief Устанавливает HDR небо и настраивает IBL освещение.
     */
    void SetEnvironment(const std::string& hdrPath, float intensity = 3.0f);
    
    /**
     * @brief Создает источник света в мире.
     */
    Entity CreateLight(float intensity = 1.0f);

    // --- Системные методы ---
    
    void Update(float deltaTime);
    void Clear();

    entt::registry& GetRegistry() { return _registry; }

private:
    World() = default;
    ~World() = default;

    entt::registry _registry;
};

} // namespace Paloma
