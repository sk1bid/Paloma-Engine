#include "World.hpp"
#include "ResourceManager.hpp"
#include "GLTFLoader.hpp"
#include "Mesh.hpp"
#include "Systems.hpp"
#include "Components.hpp"
#include <iostream>

namespace Paloma {

Entity World::CreateEntity(const std::string& name) {
    entt::entity handle = _registry.create();
    if (!name.empty()) {
        _registry.emplace<NameComponent>(handle, name);
    }
    
    // Каждая сущность по умолчанию получает трансформ
    _registry.emplace<TransformComponent>(handle);
    _registry.emplace<WorldTransformComponent>(handle);
    _registry.emplace<HierarchyComponent>(handle);
    
    return Entity(handle, &_registry);
}

Entity World::Spawn(const std::string& modelPath, simd_float3 position, simd_float3 scale, const std::string& name) {
    // 1. Загружаем модель через менеджер ресурсов.
    // Мы передаем позицию и масштаб сразу в загрузчик.
    ResourceManager::Get().LoadMesh(_registry, modelPath, position, scale, name);
    
    // 2. Автоматическая настройка скиннинга (Честный маппинг)
    // Мы находим все сущности, которые только что получили компоненты после загрузки GLTF
    auto view = _registry.view<MeshComponent, SkeletonComponent>();
    for (auto entity : view) {
        auto& meshComp = view.get<MeshComponent>(entity);
        auto& skelComp = view.get<SkeletonComponent>(entity);
        
        auto* pMesh = ResourceManager::Get().GetMesh(meshComp.mesh);
        if (pMesh && skelComp.pSkeleton) {
            // Если маппинг еще не был сделан (пустой), делаем его
            if (pMesh->jointRemapping.empty()) {
                pMesh->jointRemapping.resize(pMesh->jointNames.size(), -1);
                for (size_t i = 0; i < pMesh->jointNames.size(); ++i) {
                    for (int j = 0; j < skelComp.pSkeleton->num_joints(); ++j) {
                        if (pMesh->jointNames[i] == skelComp.pSkeleton->joint_names()[j]) {
                            pMesh->jointRemapping[i] = j;
                            break;
                        }
                    }
                }
            }
        }
    }
    
    return Entity(entt::null, &_registry);
}

void World::SetEnvironment(const std::string& hdrPath, float intensity) {
    ResourceManager::Get().LoadEnvironment(hdrPath, [this, hdrPath, intensity](EnvironmentHandle handle) {
        if (!_registry.ctx().contains<SceneMetadata>()) {
            _registry.ctx().emplace<SceneMetadata>();
        }
        auto& meta = _registry.ctx().get<SceneMetadata>();
        meta.environment = handle;
        
        // Устанавливаем интенсивность (Мясо из SandboxState)
        auto* pLight = ResourceManager::Get().GetEnvironment(handle);
        if (pLight) {
            pLight->intensity = intensity;
        }
        
        // По умолчанию добавляем один источник света, если его нет
        if (meta.lights.empty()) {
            meta.lights.push_back(Light());
        }
        
        std::cout << "[World] Environment loaded: " << hdrPath << " (Intensity: " << intensity << ")" << std::endl;
    });
}

Entity World::CreateLight(float intensity) {
    auto entity = CreateEntity("Light");
    
    if (!_registry.ctx().contains<SceneMetadata>()) {
        _registry.ctx().emplace<SceneMetadata>();
    }
    auto& meta = _registry.ctx().get<SceneMetadata>();
    
    Light light;
    // Здесь можно настроить параметры света
    meta.lights.push_back(light);
    
    return entity;
}

void World::Update(float deltaTime) {
    // Запускаем все системы движка по порядку
    updateUniversalAnimationSystem(_registry, deltaTime);
    updateAnimationSystem(_registry, deltaTime);

    // Обновляем иерархию трансформаций
    if (_registry.ctx().contains<SceneMetadata>()) {
        auto& meta = _registry.ctx().get<SceneMetadata>();
        if (meta.rootEntity != entt::null) {
            updateWorldTransforms(_registry, meta.rootEntity);
        }
    }
}

void World::Clear() {
    _registry.clear();
    if (_registry.ctx().contains<SceneMetadata>()) {
        _registry.ctx().erase<SceneMetadata>();
    }
    if (_registry.ctx().contains<SceneResourceContext>()) {
        _registry.ctx().erase<SceneResourceContext>();
    }
}

} // namespace Paloma
