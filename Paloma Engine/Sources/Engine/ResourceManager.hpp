#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include <memory>
#include <simd/simd.h>
#include <entt.hpp>
#include "Handle.hpp"
#include "Metal/Metal.hpp"

// Проброс типов для рендерера и менеджера
class Mesh;
class Material;

namespace Paloma {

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
    MeshHandle    RegisterMesh(std::shared_ptr<Mesh> mesh);
    
    MaterialHandle CreateMaterial(const std::string& name);
    MaterialHandle RegisterMaterial(std::shared_ptr<Material> material);

    // --- Доступ к данным (для использования в Рендерере) ---
    
    NS::SharedPtr<MTL::Texture> GetTexture(TextureHandle handle);
    Mesh*                       GetMesh(MeshHandle handle);
    Material*                   GetMaterial(MaterialHandle handle);

private:
    ResourceManager() = default;
    ~ResourceManager() = default;

    MTL::Device* _pDevice = nullptr;
    MTL::ResidencySet* _pResidencySet = nullptr;

    // Пул ресурсов: индекс в векторе соответствует ID в хендле
    std::vector<NS::SharedPtr<MTL::Texture>> _textures;
    std::vector<std::shared_ptr<Mesh>>       _meshes;
    std::vector<std::shared_ptr<Material>>   _materials;

    // Кэш для предотвращения повторных загрузок по пути
    std::unordered_map<std::string, TextureHandle> _textureCache;
    std::unordered_map<std::string, MeshHandle>    _meshCache;

    uint32_t _nextTextureId = 1;
    uint32_t _nextMeshId = 1;
    uint32_t _nextMaterialId = 1;
};

} // namespace Paloma
