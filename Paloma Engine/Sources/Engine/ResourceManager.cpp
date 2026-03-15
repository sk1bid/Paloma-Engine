#include "ResourceManager.hpp"
#include "Mesh.hpp"
#include "GLTFLoader.hpp"
#include "Application.hpp"
#include <iostream>
#include <MetalKit/MetalKit.hpp>
#include <Foundation/Foundation.hpp>

namespace Paloma {

void ResourceManager::Init(MTL::Device* pDevice, MTL::ResidencySet* pResidencySet) {
    _pDevice = pDevice;
    _pResidencySet = pResidencySet;
    std::cout << "[ResourceManager] Initialized." << std::endl;
}

void ResourceManager::Shutdown() {
    // Мы не вызываем .clear() здесь вручную, так как деструкторы std::vector и std::unordered_map 
    // сделают это автоматически при уничтожении синглтона. 
    // Попытка ручной очистки в неправильном порядке приводила к use-after-free.
    _pDevice = nullptr;
    _pResidencySet = nullptr;
    std::cout << "[ResourceManager] Shutdown." << std::endl;
}

TextureHandle ResourceManager::LoadTexture(const std::string& path, bool isSRGB) {
    // 1. Проверка кэша по пути
    if (_textureCache.count(path)) return _textureCache[path];

    if (!_pDevice) return TextureHandle{0};

    // 2. Создание загрузчика
    auto textureLoader = NS::TransferPtr(MTK::TextureLoader::alloc()->init(_pDevice));

    // 3. Настройка опций (мясо из GLTFLoader один-в-один)
    NS::Object* keys[2]; NS::Object* values[2]; int optCount = 0;
    keys[optCount] = MTK::TextureLoaderOptionSRGB; values[optCount] = NS::Number::number(isSRGB); optCount++;
    keys[optCount] = MTK::TextureLoaderOptionGenerateMipmaps; values[optCount] = NS::Number::number(true); optCount++;
    auto pOptions = NS::Dictionary::dictionary((const NS::Object**)values, (const NS::Object**)keys, (NS::UInteger)optCount);

    // 4. Загрузка
    NS::Error* pError = nullptr;
    auto pPathNS = NS::String::string(path.c_str(), NS::UTF8StringEncoding);
    auto tex = NS::TransferPtr(textureLoader->newTexture(NS::URL::fileURLWithPath(pPathNS), pOptions, &pError));

    if (!tex) {
        if (pError) {
            std::cerr << "[ResourceManager] Error loading texture " << path << ": " 
                      << pError->localizedDescription()->utf8String() << std::endl;
        }
        return TextureHandle{0};
    }

    // 5. Регистрация в ResidencySet (Metal 4)
    if (_pResidencySet) {
        const MTL::Allocation* alloc = reinterpret_cast<const MTL::Allocation*>(tex.get());
        _pResidencySet->addAllocations(&alloc, 1);
        _pResidencySet->commit();
    }

    // 6. Сохранение
    uint32_t id = _nextTextureId++;
    _textures.push_back(tex);
    TextureHandle handle{id};
    _textureCache[path] = handle;

    return handle;
}

TextureHandle ResourceManager::LoadTextureFromMemory(const uint8_t* pData, size_t size, bool isSRGB, const std::string& cacheKey) {
    // 1. Проверка кэша (если ключ предоставлен)
    if (!cacheKey.empty() && _textureCache.count(cacheKey)) return _textureCache[cacheKey];

    if (!_pDevice) return TextureHandle{0};

    // 2. Создание данных и загрузчика
    auto pDataNS = NS::Data::dataWithBytes(pData, (NS::UInteger)size);
    auto textureLoader = NS::TransferPtr(MTK::TextureLoader::alloc()->init(_pDevice));

    // 3. Настройка опций (мясо из GLTFLoader один-в-один)
    NS::Object* keys[2]; NS::Object* values[2]; int optCount = 0;
    keys[optCount] = MTK::TextureLoaderOptionSRGB; values[optCount] = NS::Number::number(isSRGB); optCount++;
    keys[optCount] = MTK::TextureLoaderOptionGenerateMipmaps; values[optCount] = NS::Number::number(true); optCount++;
    auto pOptions = NS::Dictionary::dictionary((const NS::Object**)values, (const NS::Object**)keys, (NS::UInteger)optCount);

    // 4. Загрузка
    NS::Error* pError = nullptr;
    auto tex = NS::TransferPtr(textureLoader->newTexture(pDataNS, pOptions, &pError));

    if (!tex) {
        if (pError) {
            std::cerr << "[ResourceManager] Error loading texture from memory: " 
                      << pError->localizedDescription()->utf8String() << std::endl;
        }
        return TextureHandle{0};
    }

    // 5. Регистрация в ResidencySet
    if (_pResidencySet) {
        const MTL::Allocation* alloc = reinterpret_cast<const MTL::Allocation*>(tex.get());
        _pResidencySet->addAllocations(&alloc, 1);
        _pResidencySet->commit();
    }

    // 6. Сохранение
    uint32_t id = _nextTextureId++;
    _textures.push_back(tex);
    TextureHandle handle{id};
    if (!cacheKey.empty()) _textureCache[cacheKey] = handle;

    return handle;
}

MeshHandle ResourceManager::LoadMesh(entt::registry& registry, const std::string& path, simd_float3 offset, simd_float3 scale, const std::string& namePrefix) {
    if (_meshCache.count(path)) {
        // Если меш уже в кэше, загрузчик всё равно вызывается для спавна сущностей в реестр
        // В будущем мы разделим "Загрузку данных" и "Спавн сущностей"
        return GLTFLoader::loadInto(registry, path, _pDevice, offset, scale, namePrefix);
    }
    
    if (!_pDevice) return MeshHandle{0};
    
    auto handle = GLTFLoader::loadInto(registry, path, _pDevice, offset, scale, namePrefix);
    
    if (handle.IsValid()) {
        _meshCache[path] = handle;
    }
    
    return handle;
}

MeshHandle ResourceManager::RegisterMesh(std::shared_ptr<Mesh> mesh) {
    if (!mesh) return MeshHandle{0};

    if (_pResidencySet) {
        for (auto& vb : mesh->vertexBuffers) {
            if (vb.pBuffer) {
                const MTL::Allocation* alloc = reinterpret_cast<const MTL::Allocation*>(vb.pBuffer);
                _pResidencySet->addAllocation(alloc);
            }
        }
        for (auto& submesh : mesh->submeshes) {
            if (submesh.indexBuffer.pBuffer) {
                const MTL::Allocation* alloc = reinterpret_cast<const MTL::Allocation*>(submesh.indexBuffer.pBuffer);
                _pResidencySet->addAllocation(alloc);
            }
        }
        _pResidencySet->commit();
    }

    uint32_t id = _nextMeshId++;
    _meshes.push_back(mesh);
    MeshHandle handle{id};
    if (!mesh->name.empty()) _meshCache[mesh->name] = handle;
    return handle;
}

MaterialHandle ResourceManager::CreateMaterial(const std::string& name) {
    auto mat = std::make_shared<Material>();
    if (!name.empty()) mat->name = NS::RetainPtr(NS::String::string(name.c_str(), NS::UTF8StringEncoding));
    return RegisterMaterial(mat);
}

MaterialHandle ResourceManager::RegisterMaterial(std::shared_ptr<Material> material) {
    if (!material) return MaterialHandle{0};
    
    // Автоматическая генерация GPU буфера для материала (Мясо из SandboxState)
    auto* pRenderer = Application::Get().GetRenderer();
    if (pRenderer && pRenderer->getMaterialsBuffer()) {
        MaterialArguments args;
        args.constants.opacityFactor = material->opacity.factor;
        args.constants.baseColorFactor = {material->baseColor.factor.x, material->baseColor.factor.y, material->baseColor.factor.z, 1.0f};
        args.constants.metallicFactor = material->metalness.factor;
        args.constants.roughnessFactor = material->roughness.factor;
        args.constants.emissiveFactor = material->emissive.factor;
        args.constants.alphaCutoff = material->alphaThreshold;
        args.constants.normalScale = material->normal.factor;
        args.constants.occlusionStrength = material->occlusion.factor;
        
        auto getID = [this](Paloma::TextureHandle h) { 
            auto tex = this->GetTexture(h);
            return tex ? tex->gpuResourceID() : MTL::ResourceID{0}; 
        };
        args.baseColorTexture = getID(material->baseColor.texture);
        args.normalTexture = getID(material->normal.texture);
        args.emissiveTexture = getID(material->emissive.texture);
        args.roughnessTexture = getID(material->roughness.texture);
        args.metalnessTexture = getID(material->metalness.texture);
        args.occlusionTexture = getID(material->occlusion.texture);
        args.opacityTexture = getID(material->opacity.texture);
        
        material->bufferView = pRenderer->getMaterialsBuffer()->copy(args);
    }

    uint32_t id = _nextMaterialId++;
    _materials.push_back(material);
    return MaterialHandle{id};
}

NS::SharedPtr<MTL::Texture> ResourceManager::GetTexture(TextureHandle handle) {
    if (!handle.IsValid() || handle.id > _textures.size()) return nullptr;
    return _textures[handle.id - 1];
}

Mesh* ResourceManager::GetMesh(MeshHandle handle) {
    if (!handle.IsValid() || handle.id > _meshes.size()) return nullptr;
    return _meshes[handle.id - 1].get();
}

Material* ResourceManager::GetMaterial(MaterialHandle handle) {
    if (!handle.IsValid() || handle.id > _materials.size()) return nullptr;
    return _materials[handle.id - 1].get();
}

void ResourceManager::LoadEnvironment(const std::string& path, std::function<void(EnvironmentHandle)> completion) {
    if (_environmentCache.count(path)) {
        if (completion) completion(_environmentCache[path]);
        return;
    }

    if (!_pDevice) {
        if (completion) completion(EnvironmentHandle{0});
        return;
    }

    // Вызываем оригинальный генератор IBL
    ImageBasedLight::generateImageBasedLight(path, _pDevice, [this, path, completion](ImageBasedLight* pLight, NS::Error* pError) {
        if (pError || !pLight) {
            if (completion) completion(EnvironmentHandle{0});
            return;
        }

        // Автоматическая регистрация текстур в ResidencySet (Metal 4 Bindless)
        // Логика перенесена один-в-один из SandboxState.cpp
        if (_pResidencySet) {
            const MTL::Allocation* iblAllocations[3] = {
                reinterpret_cast<const MTL::Allocation*>(pLight->diffuseCubeTexture.get()),
                reinterpret_cast<const MTL::Allocation*>(pLight->specularCubeTexture.get()),
                reinterpret_cast<const MTL::Allocation*>(pLight->scaleAndBiasLookupTexture.get())
            };
            _pResidencySet->addAllocations(iblAllocations, 3);
            _pResidencySet->commit();
        }

        // Сохраняем в пул
        uint32_t id = _nextEnvironmentId++;
        _environments.push_back(std::shared_ptr<ImageBasedLight>(pLight));
        EnvironmentHandle handle{id};
        _environmentCache[path] = handle;

        if (completion) completion(handle);
    });
}

ImageBasedLight* ResourceManager::GetEnvironment(EnvironmentHandle handle) {
    if (!handle.IsValid() || handle.id > _environments.size()) return nullptr;
    return _environments[handle.id - 1].get();
}

} // namespace Paloma
