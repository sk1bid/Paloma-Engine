#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include <memory>
#include <simd/simd.h>
#include <entt.hpp>
#include <functional>
#include "Handle.hpp"
#include "Metal/Metal.hpp"
#include "ImageBasedLight.hpp"
#include "Primitives/PrimitiveBuilder.hpp"
#include "Animation.hpp"
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/animation/runtime/animation.h>

// Проброс типов для рендерера и менеджера
class Mesh;
class Material;

namespace Paloma {

struct ModelCamera {
    bool isPerspective = true;
    float fov = 45.0f;
    float nearZ = 0.1f;
    float farZ = 1000.0f;
};

/**
 * @brief Описание одного узла в 3D модели (ноды).
 * Используется для воссоздания иерархии в ECS.
 */
struct ModelNode {
    std::string name;
    simd_float4x4 localTransform = matrix_identity_float4x4;
    simd_float3 position = {0,0,0};
    simd_quatf rotation = simd_quaternion(0.0f, 0.0f, 0.0f, 1.0f);
    simd_float3 scale = {1,1,1};
    bool hasMatrix = false;
    
    MeshHandle mesh;
    SkeletonHandle skeleton;
    std::vector<AnimationHandle> animations;
    std::unique_ptr<ModelCamera> camera;

    // Данные для скиннинга (копируем из GLTF для инициализации меша при спавне)
    std::vector<std::string> jointNames;
    std::vector<simd_float4x4> inverseBindMatrices;
    
    std::vector<size_t> children; // Индексы в общем списке нод ModelResource
};

/**
 * @brief Полное описание 3D модели, загруженное в память.
 */
struct ModelResource {
    std::string path;
    std::vector<ModelNode> nodes;
    std::vector<size_t> sceneRoots; // Индексы узлов, которые являются корнями в сцене GLTF
    std::vector<AnimationResource> trsAnimations; // Анимации нод (не скелетные)
};

/**
 * @brief ResourceManager — центральный хаб для всех ассетов.
 * Отвечает за загрузку, кэширование и регистрацию ресурсов в ResidencySet (Metal 4).
 */
class ResourceManager {
public:
    static ResourceManager& Get() {
        static ResourceManager instance;
        return instance;
    }

    /**
     * @brief Инициализация менеджера (нужна для доступа к Metal).
     */
    void Init(MTL::Device* pDevice, MTL::ResidencySet* pResidencySet);
    
    /**
     * @brief Очистка всех ресурсов.
     */
    void Shutdown();

    // --- Загрузка ресурсов (возвращают хендлы) ---
    
    TextureHandle LoadTexture(const std::string& path, bool isSRGB = true);
    TextureHandle LoadTextureFromMemory(const uint8_t* pData, size_t size, bool isSRGB = true, const std::string& cacheKey = "");
    
    /**
     * @brief Загружает модель из .glb файла и возвращает хендл на её меш.
     * Внутри использует GLTFLoader для парсинга.
     */
    MeshHandle    LoadMesh(entt::registry& registry, const std::string& path, simd_float3 offset = {0,0,0}, simd_float3 scale = {1,1,1}, const std::string& namePrefix = "");
    
    /**
     * @brief Создает и кэширует меш на основе сгенерированных данных примитива.
     */
    MeshHandle    LoadPrimitive(const PrimitiveData& data, const std::string& name);
    MeshHandle    RegisterMesh(std::shared_ptr<Mesh> mesh);
    
    MaterialHandle CreateMaterial(const std::string& name);
    
    /**
     * @brief Быстрое создание базового PBR материала (Raylib-style).
     */
    MaterialHandle CreateMaterialPBR(simd_float3 color, float roughness = 0.5f, float metallic = 0.0f, const std::string& name = "");
    
    MaterialHandle RegisterMaterial(std::shared_ptr<Material> material);

    /**
     * @brief Асинхронно загружает и генерирует освещение (IBL) из HDR панорамы.
     */
    void           LoadEnvironment(const std::string& path, std::function<void(EnvironmentHandle)> completion);

    SkeletonHandle  LoadSkeleton(const std::string& path);
    SkeletonHandle  RegisterSkeleton(std::shared_ptr<ozz::animation::Skeleton> skeleton);
    AnimationHandle LoadAnimation(const std::string& path);
    AnimationHandle RegisterAnimation(std::shared_ptr<ozz::animation::Animation> animation);

    /**
     * @brief Загружает всю 3D модель (GLTF/GLB) в менеджер ресурсов.
     * Возвращает хендл на структуру модели, которую можно "инстанцировать" в мире.
     */
    ModelHandle    LoadModel(const std::string& path);

    // --- Доступ к данным (для использования в Рендерере) ---
    
    NS::SharedPtr<MTL::Texture> GetTexture(TextureHandle handle);
    Mesh*                       GetMesh(MeshHandle handle);
    Material*                   GetMaterial(MaterialHandle handle);
    ImageBasedLight*            GetEnvironment(EnvironmentHandle handle);
    ozz::animation::Skeleton*   GetSkeleton(SkeletonHandle handle);
    ozz::animation::Animation*  GetAnimation(AnimationHandle handle);
    ModelResource*              GetModel(ModelHandle handle);

private:
    ResourceManager() = default;
    ~ResourceManager();

    MTL::Device* _pDevice = nullptr;
    MTL::ResidencySet* _pResidencySet = nullptr;

    // Пул ресурсов: индекс в векторе соответствует ID в хендле
    std::vector<NS::SharedPtr<MTL::Texture>> _textures;
    std::vector<std::shared_ptr<Mesh>>       _meshes;
    std::vector<std::shared_ptr<Material>>   _materials;
    std::vector<std::shared_ptr<ImageBasedLight>> _environments;
    std::vector<std::shared_ptr<ozz::animation::Skeleton>> _skeletons;
    std::vector<std::shared_ptr<ozz::animation::Animation>> _animations;
    std::vector<std::shared_ptr<ModelResource>> _models;

    // Кэш для предотвращения повторных загрузок по пути
    std::unordered_map<std::string, TextureHandle>     _textureCache;
    std::unordered_map<std::string, MeshHandle>        _meshCache;
    std::unordered_map<std::string, EnvironmentHandle> _environmentCache;
    std::unordered_map<std::string, SkeletonHandle>    _skeletonCache;
    std::unordered_map<std::string, AnimationHandle>   _animationCache;
    std::unordered_map<std::string, ModelHandle>       _modelCache;

    uint32_t _nextTextureId = 1;
    uint32_t _nextMeshId = 1;
    uint32_t _nextMaterialId = 1;
    uint32_t _nextEnvironmentId = 1;
    uint32_t _nextSkeletonId = 1;
    uint32_t _nextAnimationId = 1;
    uint32_t _nextModelId = 1;
};

} // namespace Paloma
