#pragma once
#include <entt.hpp>
#include <string>
#include <functional>
#include <memory>
#include "Entity.hpp"
#include "Handle.hpp"
#include "DrawList.hpp"
#include "Renderer.hpp"
#include "PhysicsSystem.hpp"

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
     * @brief Спавнит процедурный куб (размером 1x1x1 по умолчанию, масштабируется через параметр).
     */
    Entity SpawnCube(simd_float3 position, simd_float3 scale = {1,1,1}, const std::string& name = "Cube");

    /**
     * @brief Спавнит процедурную сферу.
     */
    Entity SpawnSphere(simd_float3 position, float radius = 1.0f, const std::string& name = "Sphere");

    /**
     * @brief Спавнит цилиндр или усеченный конус.
     */
    Entity SpawnCylinder(simd_float3 position, float radiusBottom, float radiusTop, float height, int segments = 32, const std::string& name = "Cylinder");
    
    /**
     * @brief Создает пустую сущность.
     */
    Entity CreateEntity(const std::string& name = "");

    /**
     * @brief Создает сущность-камеру.
     */
    Entity CreateCamera(float fov = 45.0f, float nearZ = 0.1f, float farZ = 1000.0f, const std::string& name = "Camera");

    // --- Окружение и Свет ---
    
    /**
     * @brief Устанавливает HDR небо и настраивает IBL освещение.
     */
    void SetEnvironment(const std::string& hdrPath, float intensity = 3.0f, std::function<void()> completion = nullptr);
    
    /**
     * @brief Создает источник света в мире.
     */
    Entity CreateLight(float intensity = 1.0f);

    /**
     * @brief Явно устанавливает активную камеру сцены (из ECS).
     */
    void SetActiveCamera(Entity cameraEntity);

    /**
     * @brief Устанавливает ручные данные камеры для текущего кадра (переопределяет ECS-камеру).
     * Используется для FlyCamera/редактора.
     */
    void SetMainCamera(const CameraData* cameraData);

    /**
     * @brief Включает или выключает каркасный режим отрисовки (Wireframe).
     */
    void SetWireframe(bool enabled) { _wireframeEnabled = enabled; }
    bool IsWireframeEnabled() const { return _wireframeEnabled; }

    void SetPhysicsDebug(bool enabled) { _physicsDebugEnabled = enabled; }
    bool IsPhysicsDebugEnabled() const { return _physicsDebugEnabled; }

    // --- Системные методы ---
    
    void Update(float deltaTime);
    void Render(class RendererInterface* pRenderer);
    void Clear();

    entt::registry& GetRegistry() { return _registry; }
    bool IsDestroying() const { return _isDestroying; }
    
    PhysicsSystem& GetPhysics() { 
        if (!_pPhysicsSystem) {
            _pPhysicsSystem = std::make_unique<PhysicsSystem>();
            _pPhysicsSystem->Init();
        }
        return *_pPhysicsSystem; 
    }

private:
    World() = default;
    ~World() = default;

    entt::registry _registry;
    CameraData _manualCamera;
    bool _useManualCamera = false;
    entt::entity _activeCameraEntity = entt::null;
    bool _wireframeEnabled = false;
    bool _physicsDebugEnabled = false;
    
    std::atomic<bool> _isDestroying{false};
    std::unique_ptr<PhysicsSystem> _pPhysicsSystem;
};

} // namespace Paloma
