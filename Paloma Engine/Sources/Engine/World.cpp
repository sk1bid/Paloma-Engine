#include "World.hpp"
#include "Renderer.hpp"
#include "DrawList.hpp"
#include "ResourceManager.hpp"
#include "GLTFLoader.hpp"
#include "Mesh.hpp"
#include "Systems.hpp"
#include "Components.hpp"
#include "Primitives/PrimitiveBuilder.hpp"
#include "Debug.hpp"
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
    // 1. Загружаем рецепт модели (чистые данные)
    auto modelHandle = ResourceManager::Get().LoadModel(modelPath);
    if (!modelHandle.IsValid()) return Entity(entt::null, &_registry);

    auto* modelData = ResourceManager::Get().GetModel(modelHandle);
    if (!modelData) return Entity(entt::null, &_registry);

    // Подготовка контекстов сцены
    if (!_registry.ctx().contains<SceneResourceContext>()) _registry.ctx().emplace<SceneResourceContext>();
    auto& ctx = _registry.ctx().get<SceneResourceContext>();

    if (!_registry.ctx().contains<SceneMetadata>()) _registry.ctx().emplace<SceneMetadata>();
    auto& meta = _registry.ctx().get<SceneMetadata>();

    // Регистрация TRS-анимаций в глобальном контексте
    size_t animBaseIndex = ctx.animations.size();
    for (auto& anim : modelData->trsAnimations) {
        auto copy = anim; copy.name = name + anim.name;
        ctx.animations.push_back(copy);
    }

    // Model Root Entity
    entt::entity modelRoot = _registry.create();
    _registry.emplace<NameComponent>(modelRoot, name.empty() ? "ModelRoot" : name);
    TransformComponent rootTC; rootTC.position = position; rootTC.scale = scale; rootTC.isDirty = true;
    _registry.emplace<TransformComponent>(modelRoot, rootTC);
    _registry.emplace<WorldTransformComponent>(modelRoot);
    _registry.emplace<HierarchyComponent>(modelRoot);
    
    if (meta.rootEntity == entt::null) {
        meta.rootEntity = _registry.create();
        _registry.emplace<NameComponent>(meta.rootEntity, "SceneRoot");
        _registry.emplace<TransformComponent>(meta.rootEntity);
        _registry.emplace<WorldTransformComponent>(meta.rootEntity);
        _registry.emplace<HierarchyComponent>(meta.rootEntity);
    }
    _registry.get<HierarchyComponent>(meta.rootEntity).children.push_back(modelRoot);
    _registry.get<HierarchyComponent>(modelRoot).parent = meta.rootEntity;

    // Создание сущностей для всех нод
    std::vector<entt::entity> nodeEntities(modelData->nodes.size());
    for (size_t i = 0; i < modelData->nodes.size(); ++i) {
        const auto& nodeData = modelData->nodes[i];
        entt::entity entity = _registry.create();
        nodeEntities[i] = entity;

        _registry.emplace<NameComponent>(entity, name + nodeData.name);
        TransformComponent tc; 
        if (nodeData.hasMatrix) {
            tc.local = nodeData.localTransform; 
            tc.isDirty = false;
        } else {
            tc.position = nodeData.position;
            tc.rotation = nodeData.rotation;
            tc.scale = nodeData.scale;
            tc.isDirty = true;
        }
        _registry.emplace<TransformComponent>(entity, tc);
        _registry.emplace<WorldTransformComponent>(entity);
        _registry.emplace<HierarchyComponent>(entity);

        if (nodeData.mesh.IsValid()) {
            _registry.emplace<MeshComponent>(entity, nodeData.mesh);
            auto* mesh = ResourceManager::Get().GetMesh(nodeData.mesh);
            if (mesh) {
                // Если у ноды есть данные скиннинга (от ozz-animation)
                if (!nodeData.jointNames.empty()) {
                    mesh->jointNames = nodeData.jointNames;
                    mesh->inverseBindMatrices = nodeData.inverseBindMatrices;
                    _registry.emplace<SkeletonComponent>(entity, nodeData.skeleton);
                    if (!nodeData.animations.empty()) {
                        auto &animator = _registry.emplace<AnimatorComponent>(entity);
                        animator.player.init(nodeData.skeleton);
                        animator.animation = nodeData.animations[0]; // Берем первую по умолчанию
                        animator.player.play(animator.animation, true);
                    }
                }
                
                // --- АВТОМАТИЧЕСКИЙ МАППИНГ СУСТАВОВ ---
                // Это то, что раньше делалось внизу World::Spawn
                if (!mesh->jointNames.empty() && _registry.all_of<SkeletonComponent>(entity)) {
                    auto& skelComp = _registry.get<SkeletonComponent>(entity);
                    auto* pSkel = ResourceManager::Get().GetSkeleton(skelComp.skeleton);
                    if (pSkel && mesh->jointRemapping.empty()) {
                        mesh->jointRemapping.resize(mesh->jointNames.size(), -1);
                        for (size_t j = 0; j < mesh->jointNames.size(); ++j) {
                            for (int k = 0; k < pSkel->num_joints(); ++k) {
                                if (mesh->jointNames[j] == pSkel->joint_names()[k]) {
                                    mesh->jointRemapping[j] = k;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        }
        if (nodeData.camera) {
            CameraComponent cc; cc.isPerspective = nodeData.camera->isPerspective;
            cc.fov = nodeData.camera->fov; cc.nearZ = nodeData.camera->nearZ; cc.farZ = nodeData.camera->farZ;
            _registry.emplace<CameraComponent>(entity, cc);
        }
    }

    // Воссоздание иерархии
    for (size_t i = 0; i < modelData->nodes.size(); ++i) {
        const auto& nodeData = modelData->nodes[i];
        entt::entity entity = nodeEntities[i];
        auto& hierarchy = _registry.get<HierarchyComponent>(entity);
        for (size_t childIdx : nodeData.children) {
            entt::entity childEnt = nodeEntities[childIdx];
            hierarchy.children.push_back(childEnt);
            _registry.get<HierarchyComponent>(childEnt).parent = entity;
        }
    }

    // Привязка корней модели к modelRoot
    auto& rootHierarchy = _registry.get<HierarchyComponent>(modelRoot);
    for (size_t rootIdx : modelData->sceneRoots) {
        entt::entity rootEnt = nodeEntities[rootIdx];
        rootHierarchy.children.push_back(rootEnt);
        _registry.get<HierarchyComponent>(rootEnt).parent = modelRoot;
    }

    // Финализация TRS-анимаций (маппинг сущностей)
    for (size_t i = 0; i < modelData->trsAnimations.size(); ++i) {
        auto &sceneAnim = ctx.animations[animBaseIndex + i];
        for (auto& channel : sceneAnim.channels) {
            if (channel.targetNodeIndex >= 0 && (size_t)channel.targetNodeIndex < nodeEntities.size()) {
                channel.targetEntity = nodeEntities[channel.targetNodeIndex];
            }
        }
    }

    if (!modelData->trsAnimations.empty()) {
        auto& player = _registry.emplace<AnimationPlayerComponent>(modelRoot);
        player.animationIndex = (int)animBaseIndex;
        player.isPlaying = true; player.loop = true;
    }

    return Entity(modelRoot, &_registry);
}

Entity World::SpawnCube(simd_float3 position, simd_float3 scale, const std::string& name) {
    auto data = PrimitiveBuilder::CreateCube(1.0f, 1.0f, 1.0f);
    auto meshHandle = ResourceManager::Get().LoadPrimitive(data, "Primitive_Cube");

    Entity entity = CreateEntity(name);
    entity.Add<MeshComponent>(meshHandle);
    
    auto& transform = entity.Get<TransformComponent>();
    transform.position = position;
    transform.scale = scale;
    transform.isDirty = true;
    
    return entity;
}

Entity World::SpawnSphere(simd_float3 position, float radius, const std::string& name) {
    auto data = PrimitiveBuilder::CreateSphere(1.0f, 32, 32);
    auto meshHandle = ResourceManager::Get().LoadPrimitive(data, "Primitive_Sphere");

    Entity entity = CreateEntity(name);
    entity.Add<MeshComponent>(meshHandle);
    
    auto& transform = entity.Get<TransformComponent>();
    transform.position = position;
    // Сфера радиуса 1.0 имеет диаметр 2.0. Поэтому масштаб = radius * 2
    float d = radius * 2.0f;
    transform.scale = {d, d, d};
    transform.isDirty = true;
    
    return entity;
}

Entity World::SpawnCylinder(simd_float3 position, float radiusBottom, float radiusTop, float height, int segments, const std::string& name) {
    auto data = PrimitiveBuilder::CreateCylinderEx(radiusBottom, radiusTop, height, segments);
    auto meshHandle = ResourceManager::Get().LoadPrimitive(data, name);

    Entity entity = CreateEntity(name);
    entity.Add<MeshComponent>(meshHandle);
    
    auto& transform = entity.Get<TransformComponent>();
    transform.position = position;
    transform.isDirty = true;
    
    return entity;
}

void World::SetEnvironment(const std::string& hdrPath, float intensity, std::function<void()> completion) {
    ResourceManager::Get().LoadEnvironment(hdrPath, [this, hdrPath, intensity, completion](EnvironmentHandle handle) {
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
        
        if (completion) completion();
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
    // 0. Выполняем пользовательские скрипты
    auto scriptView = _registry.view<NativeScriptComponent>();
    for (auto entityHandle : scriptView) {
        auto& comp = scriptView.get<NativeScriptComponent>(entityHandle);
        if (comp.script) {
            comp.script(Entity(entityHandle, &_registry), deltaTime);
        }
    }

    // 1. Обновляем физику (если она инициализирована)
    if (_pPhysicsSystem) {
        _pPhysicsSystem->Update(deltaTime, _registry);
        
        if (_physicsDebugEnabled) {
            _pPhysicsSystem->DrawDebug();
        }
    }

    // 2. Запускаем все системы анимации движка по порядку
    updateUniversalAnimationSystem(_registry, deltaTime);
    updateAnimationSystem(_registry, deltaTime);

    // 3. Обновляем иерархию трансформаций для всех корневых объектов (без родителя)
    auto view = _registry.view<HierarchyComponent>();
    for (auto entity : view) {
        auto& hierarchy = view.get<HierarchyComponent>(entity);
        if (hierarchy.parent == entt::null) {
            updateWorldTransforms(_registry, entity);
        }
    }

    // 4. СБРОС DIRTY ФЛАГОВ: после физики и обновления иерархии всё синхронизировано.
    auto dirtyView = _registry.view<TransformComponent>();
    for (auto entity : dirtyView) {
        dirtyView.get<TransformComponent>(entity).isDirty = false;
    }
}

Entity World::CreateCamera(float fov, float nearZ, float farZ, const std::string& name) {
    Entity entity = CreateEntity(name);
    CameraComponent cc;
    cc.fov = fov;
    cc.nearZ = nearZ;
    cc.farZ = farZ;
    entity.Add<CameraComponent>(cc);
    
    // Если активной камеры нет, автоматически делаем её активной
    if (_activeCameraEntity == entt::null) {
        _activeCameraEntity = entity;
    }
    
    return entity;
}

void World::SetActiveCamera(Entity cameraEntity) {
    if (cameraEntity.IsValid() && cameraEntity.Has<CameraComponent>()) {
        _activeCameraEntity = cameraEntity;
    }
}

void World::SetMainCamera(const CameraData* cameraData) {
    if (cameraData) {
        _manualCamera = *cameraData;
        _useManualCamera = true;
    } else {
        _useManualCamera = false;
    }
}

void World::Render(RendererInterface* pRenderer) {
    if (!pRenderer || _isDestroying) return;

    // 1. Формирование DrawList
    DrawList drawList;
    
    // --- ДИАГНОСТИКА ХОСТА ---
    static int frameCounter = 0;
    bool shouldLog = (frameCounter % 60 == 0); // Логаем раз в секунду
    if (shouldLog) {
        auto view = _registry.view<MeshComponent, WorldTransformComponent>();
        size_t renderableCount = std::distance(view.begin(), view.end());
        std::cout << "[World::Render] Frame: " << frameCounter 
                  << " | Total Entities: " << _registry.storage<entt::entity>().size() 
                  << " | Renderable Entities: " << renderableCount << std::endl;
    }

    // 2. Определяем камеру
    CameraData activeCamera;
    
    if (_useManualCamera) {
        activeCamera = _manualCamera;
    } else {
        // Пытаемся использовать явно заданную камеру из ECS
        if (_activeCameraEntity != entt::null && _registry.valid(_activeCameraEntity) && _registry.all_of<CameraComponent, WorldTransformComponent>(_activeCameraEntity)) {
            auto& cc = _registry.get<CameraComponent>(_activeCameraEntity);
            auto& wt = _registry.get<WorldTransformComponent>(_activeCameraEntity);
            activeCamera.viewMatrix = simd_inverse(wt.world);
            activeCamera.position = { wt.world.columns[3].x, wt.world.columns[3].y, wt.world.columns[3].z };
            activeCamera.fov = cc.fov;
            activeCamera.nearZ = cc.nearZ;
            activeCamera.farZ = cc.farZ;
        } else {
            // Фолбэк: ищем любую первую попавшуюся камеру (на случай если активная удалена)
            auto cameraView = _registry.view<CameraComponent, WorldTransformComponent>();
            if (cameraView.begin() != cameraView.end()) {
                auto entity = *cameraView.begin();
                auto& cc = cameraView.get<CameraComponent>(entity);
                auto& wt = cameraView.get<WorldTransformComponent>(entity);
                activeCamera.viewMatrix = simd_inverse(wt.world);
                activeCamera.position = { wt.world.columns[3].x, wt.world.columns[3].y, wt.world.columns[3].z };
                activeCamera.fov = cc.fov;
                activeCamera.nearZ = cc.nearZ;
                activeCamera.farZ = cc.farZ;
                _activeCameraEntity = entity; // Запоминаем как активную
            }
        }
    }

    // 3. Рассчитываем суммарное количество суставов для скиннинга в этом кадре
    size_t totalNeededJoints = 0;
    auto animView = _registry.view<AnimatorComponent, SkeletonComponent, MeshComponent, WorldTransformComponent>();
    for (auto [entity, animator, skeleton, meshComp, worldTrans] : animView.each()) {
        auto* mesh = ResourceManager::Get().GetMesh(meshComp.mesh);
        auto* pSkel = ResourceManager::Get().GetSkeleton(skeleton.skeleton);
        if (mesh && pSkel && !mesh->jointRemapping.empty()) {
            totalNeededJoints += mesh->jointRemapping.size();
        }
    }

    // 4. Получаем доступ к буферу скиннинга
    simd_float4x4* gpuMatrices = (simd_float4x4*)pRenderer->lockSkinningBuffer(totalNeededJoints);
    uint32_t currentGlobalJointOffset = 0;

    frameCounter++;

    // 5. Собираем меши для отрисовки
    auto renderView = _registry.view<MeshComponent, WorldTransformComponent>();
    matrix_float4x4 viewMatrix = activeCamera.viewMatrix;

    for (auto [entity, meshComp, worldTrans] : renderView.each()) {
        auto* mesh = ResourceManager::Get().GetMesh(meshComp.mesh);
        if (!mesh) continue;

        // Расчет глубины для сортировки
        simd_float4 localPos = {worldTrans.world.columns[3].x,
                               worldTrans.world.columns[3].y,
                               worldTrans.world.columns[3].z, 1.0f};
        simd_float4 modelViewPos4 = matrix_multiply(viewMatrix, localPos);
        simd_float3 modelViewPos = {modelViewPos4.x, modelViewPos4.y, modelViewPos4.z};

        // СТРОГАЯ СИНХРОНИЗАЦИЯ: hasSkinning true только если сущность была в animView
        bool hasSkinning = _registry.all_of<AnimatorComponent, SkeletonComponent>(entity) && !mesh->jointRemapping.empty();
        uint32_t entityJointOffset = 0;

        // Если у объекта есть анимация — рассчитываем её прямо сейчас
        if (hasSkinning && gpuMatrices) {
            auto& animator = _registry.get<AnimatorComponent>(entity);
            const auto& animatedMatrices = animator.player.getJointMatrices();

            entityJointOffset = currentGlobalJointOffset;
            uint32_t jointsInThisMesh = (uint32_t)mesh->jointRemapping.size();

            // Защита от переполнения глобального буфера
            if (entityJointOffset + jointsInThisMesh <= totalNeededJoints) {
                for (uint32_t i = 0; i < jointsInThisMesh; i++) {
                    int ozzIdx = mesh->jointRemapping[i];
                    simd_float4x4 ibm = (i < mesh->inverseBindMatrices.size()) ? mesh->inverseBindMatrices[i] : matrix_identity_float4x4;

                    if (ozzIdx >= 0 && (size_t)ozzIdx < animatedMatrices.size()) {
                        gpuMatrices[entityJointOffset + i] = simd_mul(animatedMatrices[ozzIdx], ibm);
                    } else {
                        gpuMatrices[entityJointOffset + i] = ibm;
                    }
                }
                currentGlobalJointOffset += jointsInThisMesh;
            } else {
                hasSkinning = false; // Отключаем скиннинг, если не влезли (рассинхрон)
            }
        }

        MaterialOverrideComponent* overrides = _registry.try_get<MaterialOverrideComponent>(entity);

        for (const auto& submesh : mesh->submeshes) {
            RenderCommand cmd = {};
            cmd.mesh = meshComp.mesh;
            
            // Безопасный выбор материала с поддержкой переопределения
            if (submesh.materialIndex < mesh->materials.size()) {
                cmd.materialIndex = submesh.materialIndex;
                auto matHandle = mesh->materials[submesh.materialIndex];
                
                // Если у сущности есть свой материал, используем его
                if (overrides && submesh.materialIndex < overrides->materials.size() && overrides->materials[submesh.materialIndex].IsValid()) {
                    matHandle = overrides->materials[submesh.materialIndex];
                }
                
                cmd.material = matHandle;
            } else {
                std::cerr << "[World::Render] ERROR: Invalid material index " << submesh.materialIndex << " in mesh " << mesh->name << std::endl;
                continue;
            }
            cmd.indexCount = (uint32_t)submesh.indexCount;
            cmd.indexOffset = (uint32_t)submesh.indexBuffer.offset;
            cmd.indexType = submesh.indexType;
            cmd.primitiveType = submesh.primitiveType;

            cmd.viewDepth = modelViewPos.z;

            cmd.worldMatrix = worldTrans.world;
            cmd.hasSkinning = hasSkinning;
            cmd.skinningBufferOffset = entityJointOffset;

            drawList.AddCommand(cmd);
        }
        }

        // 6. Собираем свет из метаданных ECS
        if (_registry.ctx().contains<SceneMetadata>()) {
        auto& meta = _registry.ctx().get<SceneMetadata>();
        for (const auto& light : meta.lights) {
            drawList.AddLight(light);
        }

        // 7. Настройка IBL (Окружения)
        if (meta.environment.IsValid()) {
            auto* ibl = ResourceManager::Get().GetEnvironment(meta.environment);
            if (ibl) {
                EnvironmentData envData;
                envData.isValid = true;
                envData.diffuseTexture = ibl->diffuseCubeTexture->gpuResourceID();
                envData.specularTexture = ibl->specularCubeTexture->gpuResourceID();
                envData.lookupTexture = ibl->scaleAndBiasLookupTexture->gpuResourceID();
                envData.intensity = ibl->intensity;
                envData.specularMipLevelCount = ibl->specularMipLevelCount;
                envData.readyEvent = ibl->readyEvent.get();
                drawList.SetEnvironmentData(envData);
            }
        }
        }

        // 8. Передаем настройки камеры
        drawList.SetCameraData(activeCamera);

        // 8.5 Передаем отладочные линии
        drawList.SetDebugLines(Debug::GetLines());
        Debug::Clear();

        // 8.6 Передаем флаг каркасного режима
        drawList.SetWireframe(_wireframeEnabled);

        // 9. Отправляем на отрисовку
        pRenderer->submit(drawList);
        }

void World::Clear() {
    std::cout << "[World::Clear] Starting destruction process..." << std::endl;
    _isDestroying = true;
    
    std::cout << "[World::Clear] Breaking Hierarchy links..." << std::endl;
    _registry.clear<HierarchyComponent>();
    
    std::cout << "[World::Clear] Destroying Animators (OzzPlayers)..." << std::endl;
    _registry.clear<AnimatorComponent>();
    
    std::cout << "[World::Clear] Destroying Skeletons..." << std::endl;
    _registry.clear<SkeletonComponent>();
    
    std::cout << "[World::Clear] Destroying Meshes..." << std::endl;
    _registry.clear<MeshComponent>();
    
    std::cout << "[World::Clear] Resetting Physics..." << std::endl;
    if (_pPhysicsSystem) {
        auto& bi = _pPhysicsSystem->GetBodyInterface();
        auto view = _registry.view<RigidBodyComponent>();
        for (auto entity : view) {
            auto& rb = view.get<RigidBodyComponent>(entity);
            if (!rb.bodyID.IsInvalid()) {
                bi.RemoveBody(rb.bodyID);
                bi.DestroyBody(rb.bodyID);
            }
        }
    }
    
    std::cout << "[World::Clear] Clearing remaining entities..." << std::endl;
    _registry.clear();
    
    std::cout << "[World::Clear] Destruction complete." << std::endl;
    _isDestroying = false;
}

} // namespace Paloma
