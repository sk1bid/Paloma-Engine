#include "ResourceManager.hpp"
#include "Mesh.hpp"
#include "GLTFLoader.hpp"
#include "OzzLoader.hpp"
#include "Application.hpp"
#include <iostream>
#include <MetalKit/MetalKit.hpp>
#include <Foundation/Foundation.hpp>

namespace Paloma {

ResourceManager::~ResourceManager() {
    _textures.clear();
    _meshes.clear();
    _materials.clear();
    _environments.clear();
    _models.clear();
    
    for (auto& s : _skeletons) s.reset();
    _skeletons.clear();
    
    for (auto& a : _animations) a.reset();
    _animations.clear();
}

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

MeshHandle ResourceManager::LoadPrimitive(const PrimitiveData& data, const std::string& name) {
    if (!name.empty() && _meshCache.count(name)) return _meshCache[name];
    if (!_pDevice) return MeshHandle{0};

    auto mesh = std::make_shared<Mesh>();
    mesh->name = name;

    // Сборка интерливированного буфера вершин (stride = 56)
    // 0: pos(float4), 16: norm(float3), 32: tan(float4), 48: uv0(float2)
    struct Vertex {
        simd_float4 position;
        simd_float4 normal;
        simd_float4 tangent;
        simd_float2 uv;
    };

    std::vector<Vertex> vertices(data.vertices.size());
    for (size_t i = 0; i < data.vertices.size(); ++i) {
        vertices[i].position = {data.vertices[i].position.x, data.vertices[i].position.y, data.vertices[i].position.z, 1.0f};
        vertices[i].normal = {data.vertices[i].normal.x, data.vertices[i].normal.y, data.vertices[i].normal.z, 0.0f};
        // Генерируем фейковый тангенс (для PBR нужен)
        vertices[i].tangent = {1.0f, 0.0f, 0.0f, 1.0f}; 
        vertices[i].uv = data.vertices[i].texCoord;
    }

    mesh->vertexFormat.positionOffset = offsetof(Vertex, position);
    mesh->vertexFormat.normalOffset = offsetof(Vertex, normal);
    mesh->vertexFormat.tangentOffset = offsetof(Vertex, tangent);
    mesh->vertexFormat.texCoord0Offset = offsetof(Vertex, uv);
    mesh->vertexFormat.stride = sizeof(Vertex); // КРИТИЧНО: Используем реальный размер структуры с учетом паддинга C++
    mesh->vertexCount = vertices.size();

    // Создаем вершинный буфер
    size_t vSize = vertices.size() * sizeof(Vertex);
    auto vBuf = _pDevice->newBuffer(vSize, MTL::ResourceStorageModeShared);
    memcpy(vBuf->contents(), vertices.data(), vSize);
    mesh->vertexBuffers.push_back({vBuf, 0, vSize});

    // Создаем индексный буфер
    size_t iSize = data.indices.size() * sizeof(uint32_t);
    auto iBuf = _pDevice->newBuffer(iSize, MTL::ResourceStorageModeShared);
    memcpy(iBuf->contents(), data.indices.data(), iSize);
    
    // Создаем дефолтный материал для примитива
    auto defaultMat = std::make_shared<Material>();
    defaultMat->baseColor.factor = {0.8f, 0.8f, 0.8f};
    defaultMat->roughness.factor = 0.5f;
    defaultMat->metalness.factor = 0.0f;
    auto matHandle = RegisterMaterial(defaultMat);
    mesh->materials.push_back(matHandle);

    Submesh submesh(MTL::PrimitiveTypeTriangle, {iBuf, 0, iSize}, MTL::IndexTypeUInt32, data.indices.size(), 0);
    mesh->submeshes.push_back(submesh);

    return RegisterMesh(mesh);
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

MaterialHandle ResourceManager::CreateMaterialPBR(simd_float3 color, float roughness, float metallic, const std::string& name) {
    auto mat = std::make_shared<Material>();
    if (!name.empty()) mat->name = NS::RetainPtr(NS::String::string(name.c_str(), NS::UTF8StringEncoding));
    mat->baseColor.factor = color;
    mat->roughness.factor = roughness;
    mat->metalness.factor = metallic;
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

SkeletonHandle ResourceManager::LoadSkeleton(const std::string& path) {
    if (_skeletonCache.count(path)) return _skeletonCache[path];

    auto skeleton = std::make_shared<ozz::animation::Skeleton>();
    if (!OzzLoader::loadSkeleton(path, *skeleton)) {
        std::cerr << "[ResourceManager] Failed to load skeleton: " << path << std::endl;
        return SkeletonHandle{0};
    }

    uint32_t id = _nextSkeletonId++;
    _skeletons.push_back(skeleton);
    SkeletonHandle handle{id};
    _skeletonCache[path] = handle;
    return handle;
}

SkeletonHandle ResourceManager::RegisterSkeleton(std::shared_ptr<ozz::animation::Skeleton> skeleton) {
    if (!skeleton) return SkeletonHandle{0};
    uint32_t id = _nextSkeletonId++;
    _skeletons.push_back(skeleton);
    return SkeletonHandle{id};
}

AnimationHandle ResourceManager::LoadAnimation(const std::string& path) {
    if (_animationCache.count(path)) return _animationCache[path];

    auto animation = std::make_shared<ozz::animation::Animation>();
    if (!OzzLoader::loadAnimation(path, *animation)) {
        std::cerr << "[ResourceManager] Failed to load animation: " << path << std::endl;
        return AnimationHandle{0};
    }

    uint32_t id = _nextAnimationId++;
    _animations.push_back(animation);
    AnimationHandle handle{id};
    _animationCache[path] = handle;
    return handle;
}

AnimationHandle ResourceManager::RegisterAnimation(std::shared_ptr<ozz::animation::Animation> animation) {
    if (!animation) return AnimationHandle{0};
    uint32_t id = _nextAnimationId++;
    _animations.push_back(animation);
    return AnimationHandle{id};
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

ozz::animation::Skeleton* ResourceManager::GetSkeleton(SkeletonHandle handle) {
    if (!handle.IsValid() || handle.id > _skeletons.size()) return nullptr;
    return _skeletons[handle.id - 1].get();
}

ozz::animation::Animation* ResourceManager::GetAnimation(AnimationHandle handle) {
    if (!handle.IsValid() || handle.id > _animations.size()) return nullptr;
    return _animations[handle.id - 1].get();
}

ModelResource* ResourceManager::GetModel(ModelHandle handle) {
    if (!handle.IsValid() || handle.id > _models.size()) return nullptr;
    return _models[handle.id - 1].get();
}

ModelHandle ResourceManager::LoadModel(const std::string& path) {
    if (_modelCache.count(path)) return _modelCache[path];

    if (!_pDevice) return ModelHandle{0};

    // --- ФАЗА 3: Здесь мы будем вызывать GLTFLoader::loadModelData ---
    // Пока возвращаем 0, так как загрузчик еще не переписан.
    return ModelHandle{0};
}

} // namespace Paloma
