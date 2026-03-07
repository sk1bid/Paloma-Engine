//
//  GLTFLoader.cpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#include "GLTFLoader.hpp"
#include "OzzRuntimeBuilder.hpp"
#include "AAPLMathUtilities.h"
#include "Components.hpp"
#include "Material.hpp"
#include "Mesh.hpp"
#include "Scene.hpp"
#include "tiny_gltf.h"
#include <iostream>
#include <set>

// Helper: GLTF matrix (column-major double[16]) -> simd_float4x4
static simd_float4x4 toSimdMatrix(const std::vector<double> &m) {
  if (m.size() != 16)
    return matrix_identity_float4x4;
  simd_float4x4 result;
  for (int col = 0; col < 4; col++) {
    for (int row = 0; row < 4; row++) {
      result.columns[col][row] = (float)m[col * 4 + row];
    }
  }
  return result;
}

// Helper: Compose TRS -> matrix
static simd_float4x4 composeMatrix(const std::vector<double> &t,
                                   const std::vector<double> &r,
                                   const std::vector<double> &s) {
  // Translation
  simd_float4x4 T = matrix_identity_float4x4;
  if (t.size() == 3) {
    T = matrix4x4_translation((float)t[0], (float)t[1], (float)t[2]);
  }

  // Rotation (GLTF quaternion: x,y,z,w)
  simd_float4x4 R = matrix_identity_float4x4;
  if (r.size() == 4) {
    simd_quatf q =
        simd_quaternion((float)r[0], (float)r[1], (float)r[2], (float)r[3]);
    R = simd_matrix4x4(q);
  }

  // Scale
  simd_float4x4 S = matrix_identity_float4x4;
  if (s.size() == 3) {
    S = matrix4x4_scale((float)s[0], (float)s[1], (float)s[2]);
  }

  // TRS order: T * R * S
  return simd_mul(T, simd_mul(R, S));
}

Scene *GLTFLoader::load(const std::string &path, MTL::Device *pDevice) {
  tinygltf::Model model;
  tinygltf::TinyGLTF loader;
  std::string err, warn;

  bool success = false;
  if (path.find(".glb") != std::string::npos) {
    success = loader.LoadBinaryFromFile(&model, &err, &warn, path);
  } else {
    success = loader.LoadASCIIFromFile(&model, &err, &warn, path);
  }

  if (!warn.empty())
    std::cout << "GLTF Warning: " << warn << std::endl;
  if (!err.empty())
    std::cerr << "GLTF Error: " << err << std::endl;
  if (!success)
    return nullptr;

  auto scene = new Scene();
  auto &registry = scene->registry;

  // Texture loader
  auto textureLoader =
      NS::TransferPtr(MTK::TextureLoader::alloc()->init(pDevice));

  auto keySRGB = MTK::TextureLoaderOptionSRGB;
  auto keyMips = MTK::TextureLoaderOptionGenerateMipmaps;
  auto keyStorage = MTK::TextureLoaderOptionTextureStorageMode;
  auto valTrue = NS::Number::number(true);
  auto valFalse = NS::Number::number(false);
  auto valStorage = NS::Number::number((NS::UInteger)MTL::StorageModePrivate);

  NS::Object *colorKeys[] = {keySRGB, keyMips, keyStorage};
  NS::Object *colorVals[] = {valTrue, valTrue, valStorage};
  auto colorOptions = NS::Dictionary::dictionary(colorVals, colorKeys, 3);

  NS::Object *dataVals[] = {valFalse, valTrue, valStorage};
  auto dataOptions = NS::Dictionary::dictionary(dataVals, colorKeys, 3);

  // First, determine which textures need sRGB vs linear format
  std::set<int> linearTextureIndices; // normal, metallic-roughness, occlusion
  std::set<int> srgbTextureIndices;   // baseColor, emissive

  for (auto &gltfMat : model.materials) {
    auto &pbr = gltfMat.pbrMetallicRoughness;
    if (pbr.baseColorTexture.index >= 0)
      srgbTextureIndices.insert(pbr.baseColorTexture.index);
    if (gltfMat.emissiveTexture.index >= 0)
      srgbTextureIndices.insert(gltfMat.emissiveTexture.index);
    if (pbr.metallicRoughnessTexture.index >= 0)
      linearTextureIndices.insert(pbr.metallicRoughnessTexture.index);
    if (gltfMat.normalTexture.index >= 0)
      linearTextureIndices.insert(gltfMat.normalTexture.index);
    if (gltfMat.occlusionTexture.index >= 0)
      linearTextureIndices.insert(gltfMat.occlusionTexture.index);
  }

  // Load textures - tinygltf decodes images to raw RGBA, so create textures
  // directly
  std::vector<NS::SharedPtr<MTL::Texture>> textures;

  for (int texIdx = 0; texIdx < model.textures.size(); texIdx++) {
    auto &gltfTex = model.textures[texIdx];
    if (gltfTex.source < 0 || gltfTex.source >= model.images.size()) {
      textures.push_back(nullptr);
      continue;
    }
    auto &image = model.images[gltfTex.source];

    // Determine pixel format based on texture usage
    bool isLinear = linearTextureIndices.count(texIdx) > 0;
    MTL::PixelFormat pixelFormat =
        isLinear
            ? MTL::PixelFormatRGBA8Unorm // Linear for normal/metallic/occlusion
            : MTL::PixelFormatRGBA8Unorm_sRGB; // sRGB for color/emissive

    auto texDesc = MTL::TextureDescriptor::texture2DDescriptor(
        pixelFormat, image.width, image.height,
        true // mipmapped
    );
    texDesc->setStorageMode(MTL::StorageModeShared);
    texDesc->setUsage(MTL::TextureUsageShaderRead);

    auto texture = NS::TransferPtr(pDevice->newTexture(texDesc));

    if (texture) {
      MTL::Region region = MTL::Region::Make2D(0, 0, image.width, image.height);
      texture->replaceRegion(region, 0, image.image.data(), image.width * 4);

      // Generate mipmaps
      auto cmdQueue = pDevice->newCommandQueue();
      auto cmdBuffer = cmdQueue->commandBuffer();
      auto blitEncoder = cmdBuffer->blitCommandEncoder();
      blitEncoder->generateMipmaps(texture.get());
      blitEncoder->endEncoding();
      cmdBuffer->commit();
      cmdBuffer->waitUntilCompleted();
      cmdQueue->release();

      scene->resources.push_back(texture);
    }

    textures.push_back(texture);
  }

  // Load materials
  std::vector<Material> materials;
  for (int i = 0; i < (int)model.materials.size(); i++) {
    auto &gltfMat = model.materials[i];
    Material mat;
    mat.name = NS::RetainPtr(
        NS::String::string(gltfMat.name.c_str(), NS::UTF8StringEncoding));

    std::cout << "Material [" << gltfMat.name << "]: ";

    auto &pbr = gltfMat.pbrMetallicRoughness;
    mat.baseColor.factor = {(float)pbr.baseColorFactor[0],
                            (float)pbr.baseColorFactor[1],
                            (float)pbr.baseColorFactor[2]};
    
    if (pbr.baseColorTexture.index >= 0) {
        std::cout << "BaseColorTex[" << pbr.baseColorTexture.index << "] ";
    }
    std::cout << "AlphaMode: " << gltfMat.alphaMode << std::endl;

    mat.metalness.factor = (float)pbr.metallicFactor;
    mat.roughness.factor = (float)pbr.roughnessFactor;

    if (pbr.baseColorTexture.index >= 0 &&
        pbr.baseColorTexture.index < textures.size()) {
      mat.baseColor.pTexture = textures[pbr.baseColorTexture.index];
    }
    if (pbr.metallicRoughnessTexture.index >= 0 &&
        pbr.metallicRoughnessTexture.index < textures.size()) {
      mat.metalness.pTexture = textures[pbr.metallicRoughnessTexture.index];
      mat.roughness.pTexture = textures[pbr.metallicRoughnessTexture.index];
    }
    if (gltfMat.normalTexture.index >= 0 &&
        gltfMat.normalTexture.index < textures.size()) {
      mat.normal.pTexture = textures[gltfMat.normalTexture.index];
      mat.normal.factor = (float)gltfMat.normalTexture.scale;
    }
    if (gltfMat.emissiveTexture.index >= 0 &&
        gltfMat.emissiveTexture.index < textures.size()) {
      mat.emissive.pTexture = textures[gltfMat.emissiveTexture.index];
    }
    mat.emissive.factor = {(float)gltfMat.emissiveFactor[0],
                           (float)gltfMat.emissiveFactor[1],
                           (float)gltfMat.emissiveFactor[2]};

    if (gltfMat.occlusionTexture.index >= 0 &&
        gltfMat.occlusionTexture.index < textures.size()) {
      mat.occlusion.pTexture = textures[gltfMat.occlusionTexture.index];
      mat.occlusion.factor = (float)gltfMat.occlusionTexture.strength;
    }

    if (gltfMat.alphaMode == "MASK") {
      mat.alphaMode = AlphaMode::Mask;
      mat.alphaThreshold = (float)gltfMat.alphaCutoff;
    } else if (gltfMat.alphaMode == "BLEND") {
      mat.alphaMode = AlphaMode::Blend;
    }

    materials.push_back(mat);
  }

  // Default material
  Material defaultMat;
  defaultMat.baseColor.factor = {0.8f, 0.8f, 0.8f};
  defaultMat.metalness.factor = 0.0f;
  defaultMat.roughness.factor = 0.5f;

  // Load meshes
  std::vector<std::shared_ptr<Mesh>> meshes;
  for (auto &gltfMesh : model.meshes) {
    auto mesh = std::make_shared<Mesh>();
    mesh->name = gltfMesh.name;
    
    // Карта для дедупликации материалов внутри одного меша
    // Ключ: индекс материала в GLTF, Значение: локальный индекс в mesh->materials
    std::map<int, int> gltfToLocalMaterialIndex;

    for (auto &primitive : gltfMesh.primitives) {
      // Get accessors
      int posAccessor = -1, normAccessor = -1, tanAccessor = -1,
          uv0Accessor = -1;
      for (auto &[name, idx] : primitive.attributes) {
        if (name == "POSITION")
          posAccessor = idx;
        else if (name == "NORMAL")
          normAccessor = idx;
        else if (name == "TANGENT")
          tanAccessor = idx;
        else if (name == "TEXCOORD_0")
          uv0Accessor = idx;
      }

      int jointsAccessor = primitive.attributes.count("JOINTS_0")
                               ? primitive.attributes.at("JOINTS_0")
                               : -1;
      int weightsAccessor = primitive.attributes.count("WEIGHTS_0")
                                ? primitive.attributes.at("WEIGHTS_0")
                                : -1;

      if (posAccessor < 0)
        continue;

      auto &posAcc = model.accessors[posAccessor];
      mesh->vertexCount = posAcc.count;

      if (posAcc.minValues.size() >= 3 && posAcc.maxValues.size() >= 3) {
        std::cout << "  Primitive Bounds: Min[" << posAcc.minValues[0] << ", "
                  << posAcc.minValues[1] << ", " << posAcc.minValues[2]
                  << "] Max[" << posAcc.maxValues[0] << ", "
                  << posAcc.maxValues[1] << ", " << posAcc.maxValues[2] << "]"
                  << std::endl;
      }

      // Build interleaved vertex buffer
      VertexFormat format;
      format.positionOffset = 0;
      format.normalOffset = normAccessor >= 0 ? 16 : UINT32_MAX;
      format.tangentOffset = tanAccessor >= 0 ? 32 : UINT32_MAX;
      format.texCoord0Offset = uv0Accessor >= 0 ? 48 : UINT32_MAX;
      format.jointsOffset = jointsAccessor >= 0 ? 56 : UINT32_MAX;
      format.weightsOffset = weightsAccessor >= 0 ? 64 : UINT32_MAX;
      format.stride = (jointsAccessor >= 0 || weightsAccessor >= 0) ? 80 : 56;
      mesh->vertexFormat = format;

      // Allocate vertex buffer
      size_t bufferSize = mesh->vertexCount * format.stride;
      auto vertexBuffer =
          pDevice->newBuffer(bufferSize, MTL::ResourceStorageModeShared);
      uint8_t *vertexData = (uint8_t *)vertexBuffer->contents();

      // Helper to get buffer data
      auto getBufferData = [&](int accessorIdx) -> const uint8_t * {
        if (accessorIdx < 0)
          return nullptr;
        auto &acc = model.accessors[accessorIdx];
        auto &view = model.bufferViews[acc.bufferView];
        auto &buf = model.buffers[view.buffer];
        return buf.data.data() + view.byteOffset + acc.byteOffset;
      };

      auto getStride = [&](int accessorIdx) -> size_t {
        auto &acc = model.accessors[accessorIdx];
        auto &view = model.bufferViews[acc.bufferView];
        if (view.byteStride > 0)
          return view.byteStride;

        // Правильный расчет: размер компонента * количество компонентов
        size_t componentSize = 1;
        switch (acc.componentType) {
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
          componentSize = 1;
          break;
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
          componentSize = 2;
          break;
        case TINYGLTF_COMPONENT_TYPE_FLOAT:
          componentSize = 4;
          break;
        }

        size_t numComponents = 1;
        switch (acc.type) {
        case TINYGLTF_TYPE_VEC2:
          numComponents = 2;
          break;
        case TINYGLTF_TYPE_VEC3:
          numComponents = 3;
          break;
        case TINYGLTF_TYPE_VEC4:
          numComponents = 4;
          break;
        case TINYGLTF_TYPE_SCALAR:
          numComponents = 1;
          break;
        }

        return componentSize * numComponents;
      };

      const uint8_t *posData = getBufferData(posAccessor);
      const uint8_t *normData = getBufferData(normAccessor);
      const uint8_t *tanData = getBufferData(tanAccessor);
      const uint8_t *uv0Data = getBufferData(uv0Accessor);
      const uint8_t *jointsData =
          jointsAccessor >= 0 ? getBufferData(jointsAccessor) : nullptr;
      const uint8_t *weightsData =
          weightsAccessor >= 0 ? getBufferData(weightsAccessor) : nullptr;

      size_t posStride = getStride(posAccessor);
      size_t normStride = normAccessor >= 0 ? getStride(normAccessor) : 0;
      size_t tanStride = tanAccessor >= 0 ? getStride(tanAccessor) : 0;
      size_t uv0Stride = uv0Accessor >= 0 ? getStride(uv0Accessor) : 0;
      size_t jointsStride = jointsAccessor >= 0 ? getStride(jointsAccessor) : 0;
      size_t weightsStride =
          weightsAccessor >= 0 ? getStride(weightsAccessor) : 0;

      for (size_t i = 0; i < mesh->vertexCount; i++) {
        uint8_t *vertex = vertexData + i * format.stride;

        // Position (float3 -> float4)
        const float *pos = (const float *)(posData + i * posStride);
        ((float *)vertex)[0] = pos[0];
        ((float *)vertex)[1] = pos[1];
        ((float *)vertex)[2] = pos[2];
        ((float *)vertex)[3] = 1.0f;

        // Normal (float3)
        if (normData) {
          const float *norm = (const float *)(normData + i * normStride);
          memcpy(vertex + 16, norm, 12);
        }

        // Tangent (float4)
        if (tanData) {
          const float *tan = (const float *)(tanData + i * tanStride);
          memcpy(vertex + 32, tan, 16);
        }

        // UV0 (float2) - GLTF uses top-left origin, flip Y for Metal
        if (uv0Data) {
          const float *uv = (const float *)(uv0Data + i * uv0Stride);
          float flippedUV[2] = {uv[0], 1.0f - uv[1]}; // Flip Y
          memcpy(vertex + 48, flippedUV, 8);
        }

        // Joints (ushort4)
        if (jointsData) {
          auto &acc = model.accessors[jointsAccessor];
          uint16_t *dstJoints = (uint16_t *)(vertex + 56);

          if (acc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE) {
            const uint8_t *j = jointsData + i * jointsStride;
            dstJoints[0] = j[0];
            dstJoints[1] = j[1];
            dstJoints[2] = j[2];
            dstJoints[3] = j[3];
          } else if (acc.componentType ==
                     TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT) {
            const uint16_t *j =
                (const uint16_t *)(jointsData + i * jointsStride);
            dstJoints[0] = j[0];
            dstJoints[1] = j[1];
            dstJoints[2] = j[2];
            dstJoints[3] = j[3];
          } else {
            // Fallback (e.g. float? rare for joints)
            memset(dstJoints, 0, 8);
          }
        }

        // Weights (float4)
        if (weightsData) {
          auto &acc = model.accessors[weightsAccessor];
          float *dstWeights = (float *)(vertex + 64);

          if (acc.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT) {
            const float *w = (const float *)(weightsData + i * weightsStride);
            memcpy(dstWeights, w, 16);
          } else if (acc.componentType ==
                     TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT) {
            const uint16_t *w =
                (const uint16_t *)(weightsData + i * weightsStride);
            // Normalize 0..65535 -> 0.0..1.0
            dstWeights[0] = w[0] / 65535.0f;
            dstWeights[1] = w[1] / 65535.0f;
            dstWeights[2] = w[2] / 65535.0f;
            dstWeights[3] = w[3] / 65535.0f;
          } else if (acc.componentType ==
                     TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE) {
            const uint8_t *w =
                (const uint8_t *)(weightsData + i * weightsStride);
            // Normalize 0..255 -> 0.0..1.0
            dstWeights[0] = w[0] / 255.0f;
            dstWeights[1] = w[1] / 255.0f;
            dstWeights[2] = w[2] / 255.0f;
            dstWeights[3] = w[3] / 255.0f;
          } else {
            memset(dstWeights, 0, 16);
          }
        }
      }

      scene->resources.push_back(NS::RetainPtr(vertexBuffer));
      mesh->vertexBuffers.push_back({vertexBuffer, 0, bufferSize});

      // Index buffer
      if (primitive.indices >= 0) {
        auto &idxAcc = model.accessors[primitive.indices];
        auto &idxView = model.bufferViews[idxAcc.bufferView];
        auto &idxBuf = model.buffers[idxView.buffer];

        size_t idxSize =
            idxAcc.count *
            (idxAcc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT
                 ? 2
                 : 4);
        auto indexBuffer = pDevice->newBuffer(
            idxBuf.data.data() + idxView.byteOffset + idxAcc.byteOffset,
            idxSize, MTL::ResourceStorageModeShared);

        scene->resources.push_back(NS::RetainPtr(indexBuffer));

        MTL::IndexType indexType =
            (idxAcc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT)
                ? MTL::IndexTypeUInt16
                : MTL::IndexTypeUInt32;

        int gltfMatIndex = primitive.material;
        int localMatIndex = -1;

        if (gltfMatIndex >= 0) {
            // Если мы уже добавляли этот материал в текущий меш, используем его индекс
            auto it = gltfToLocalMaterialIndex.find(gltfMatIndex);
            if (it != gltfToLocalMaterialIndex.end()) {
                localMatIndex = it->second;
            } else {
                // Иначе добавляем новый материал в список меша
                localMatIndex = (int)mesh->materials.size();
                gltfToLocalMaterialIndex[gltfMatIndex] = localMatIndex;
                if (gltfMatIndex < materials.size()) {
                    mesh->materials.push_back(materials[gltfMatIndex]);
                } else {
                    mesh->materials.push_back(defaultMat);
                }
            }
        } else {
            // Используем дефолтный материал (индекс -1 в GLTF)
            // Проверяем, не добавляли ли мы уже дефолтный материал (условно индекс -2 для карты)
            auto it = gltfToLocalMaterialIndex.find(-2);
            if (it != gltfToLocalMaterialIndex.end()) {
                localMatIndex = it->second;
            } else {
                localMatIndex = (int)mesh->materials.size();
                gltfToLocalMaterialIndex[-2] = localMatIndex;
                mesh->materials.push_back(defaultMat);
            }
        }

        mesh->submeshes.push_back(
            Submesh(MTL::PrimitiveTypeTriangle, {indexBuffer, 0, idxSize},
                    indexType, idxAcc.count,
                    localMatIndex));
      }
    }
    meshes.push_back(mesh);
  }

  // Load skins using OzzRuntimeBuilder (Legacy for characters)
  std::vector<OzzSkinData> ozzSkinDatas;
  for (int i = 0; i < (int)model.skins.size(); i++) {
    ozzSkinDatas.push_back(OzzRuntimeBuilder::buildSkeleton(model, i));
  }

  // Load animations (Ozz)
  for (int i = 0; i < (int)model.animations.size(); i++) {
    if (!ozzSkinDatas.empty() && ozzSkinDatas[0].skeleton) {
      auto anim = OzzRuntimeBuilder::buildAnimation(
          model, i, *ozzSkinDatas[0].skeleton, ozzSkinDatas[0].nodeToJoint);
      if (anim) {
        scene->ozzAnimations.push_back(std::move(anim));
      }
    }
  }

  // Create root entity
  scene->rootEntity = registry.create();
  registry.emplace<NameComponent>(scene->rootEntity,
                                  NameComponent{"SceneRoot"});
  
  TransformComponent rootTC;
  rootTC.scale = {1.0f, 1.0f, 1.0f};
  rootTC.isDirty = true;
  registry.emplace<TransformComponent>(scene->rootEntity, rootTC);
  
  registry.emplace<WorldTransformComponent>(scene->rootEntity);
  registry.emplace<HierarchyComponent>(scene->rootEntity);

  // Map GLTF node index -> entity
  std::map<int, entt::entity> nodeMap;

  // First pass: create all entities
  for (int i = 0; i < (int)model.nodes.size(); i++) {
    auto &node = model.nodes[i];
    entt::entity entity = registry.create();
    nodeMap[i] = entity;

    registry.emplace<NameComponent>(
        entity, NameComponent{node.name.empty() ? "Node" : node.name});

    TransformComponent tc;
    if (!node.matrix.empty()) {
        tc.local = toSimdMatrix(node.matrix);
        // Для простоты, если есть матрица, мы не раскладываем её на TRS, 
        // но ставим isDirty = false, чтобы система не перетерла её дефолтными значениями.
        tc.isDirty = false;
    } else {
        if (node.translation.size() == 3) {
            tc.translation = simd_make_float3((float)node.translation[0], (float)node.translation[1], (float)node.translation[2]);
        }
        if (node.rotation.size() == 4) {
            tc.rotation = simd_quaternion((float)node.rotation[0], (float)node.rotation[1], (float)node.rotation[2], (float)node.rotation[3]);
        }
        if (node.scale.size() == 3) {
            tc.scale = simd_make_float3((float)node.scale[0], (float)node.scale[1], (float)node.scale[2]);
        }
        tc.isDirty = true;
    }
    registry.emplace<TransformComponent>(entity, tc);
    registry.emplace<WorldTransformComponent>(entity);
    registry.emplace<HierarchyComponent>(entity);

    if (node.mesh >= 0 && node.mesh < (int)meshes.size()) {
      auto mesh = meshes[node.mesh];
      std::cout << "Node [" << node.name << "] has mesh [" << mesh->name << "]";

      if (node.skin >= 0 && node.skin < (int)model.skins.size()) {
        std::cout << " and skin [" << model.skins[node.skin].name << "]";
        const auto &gltfSkin = model.skins[node.skin];
        mesh->jointNames.clear();
        mesh->inverseBindMatrices.clear();
        for (int jointNodeIdx : gltfSkin.joints) {
          mesh->jointNames.push_back(model.nodes[jointNodeIdx].name);
        }

        if (gltfSkin.inverseBindMatrices >= 0) {
          auto &acc = model.accessors[gltfSkin.inverseBindMatrices];
          auto &view = model.bufferViews[acc.bufferView];
          auto &buf = model.buffers[view.buffer];
          const float *data = (const float *)(buf.data.data() +
                                               view.byteOffset + acc.byteOffset);
          for (size_t j = 0; j < acc.count; j++) {
            simd_float4x4 ibm;
            memcpy(&ibm, &data[j * 16], 64);
            mesh->inverseBindMatrices.push_back(ibm);
          }
        }

        if (node.skin < (int)ozzSkinDatas.size() && ozzSkinDatas[node.skin].skeleton) {
          auto &sd = ozzSkinDatas[node.skin];
          registry.emplace<SkeletonComponent>(
              entity, SkeletonComponent{sd.skeleton.get(), nullptr});

          if (!scene->ozzAnimations.empty()) {
            auto &animator = registry.emplace<AnimatorComponent>(entity);
            animator.player.init(*sd.skeleton);
            animator.pAnimation = scene->ozzAnimations[0].get();
            animator.player.play(*animator.pAnimation, true);
          }
        }
      } else {
        std::cout << " (STATIC)";
      }
      std::cout << std::endl;

      registry.emplace<MeshComponent>(entity, MeshComponent{mesh});
    }

    if (node.camera >= 0 && node.camera < (int)model.cameras.size()) {
        auto &gltfCam = model.cameras[node.camera];
        CameraComponent cc;
        if (gltfCam.type == "perspective") {
            cc.isPerspective = true;
            cc.fov = gltfCam.perspective.yfov * (180.0f / 3.1415926535f);
            cc.nearZ = gltfCam.perspective.znear;
            cc.farZ = gltfCam.perspective.zfar > 0 ? gltfCam.perspective.zfar : 1000.0f;
        } else {
            cc.isPerspective = false;
            cc.nearZ = gltfCam.orthographic.znear;
            cc.farZ = gltfCam.orthographic.zfar;
        }
        registry.emplace<CameraComponent>(entity, cc);
        std::cout << "Node [" << node.name << "] has CAMERA (fov: " << cc.fov << ")" << std::endl;
    }
  }

  // Move skeletons to scene for ownership
  for (auto &sd : ozzSkinDatas) {
    if (sd.skeleton) {
      scene->ozzSkeletons.push_back(std::move(sd.skeleton));
    }
  }
  // Second pass: set up hierarchy
  for (int i = 0; i < model.nodes.size(); i++) {
    auto &node = model.nodes[i];
    auto entity = nodeMap[i];
    auto &hierarchy = registry.get<HierarchyComponent>(entity);

    for (int childIdx : node.children) {
      if (nodeMap.count(childIdx)) {
        hierarchy.children.push_back(nodeMap[childIdx]);
        registry.get<HierarchyComponent>(nodeMap[childIdx]).parent = entity;
      }
    }
  }

  // Attach root nodes to scene root
  auto &rootHierarchy = registry.get<HierarchyComponent>(scene->rootEntity);
  int defaultSceneIdx = model.defaultScene >= 0 ? model.defaultScene : 0;
  if (defaultSceneIdx < model.scenes.size()) {
    for (int nodeIdx : model.scenes[defaultSceneIdx].nodes) {
      if (nodeMap.count(nodeIdx)) {
        rootHierarchy.children.push_back(nodeMap[nodeIdx]);
        registry.get<HierarchyComponent>(nodeMap[nodeIdx]).parent =
            scene->rootEntity;
      }
    }
  }

  std::cout << "Loaded GLTF: " << model.meshes.size() << " meshes, "
            << model.materials.size() << " materials, " << model.nodes.size()
            << " nodes. "
            << "Found " << model.skins.size() << " skins, "
            << model.animations.size() << " animations." << std::endl;

  // Load universal animations (Nodes)
  for (int i = 0; i < (int)model.animations.size(); i++) {
    const auto &gltfAnim = model.animations[i];
    AnimationResource ar;
    ar.name = gltfAnim.name;
    
    for (const auto &gltfSampler : gltfAnim.samplers) {
        AnimationSampler sampler;
        const auto &inputAcc = model.accessors[gltfSampler.input];
        const auto &inputView = model.bufferViews[inputAcc.bufferView];
        const auto &inputBuf = model.buffers[inputView.buffer];
        const float *times = (const float *)(inputBuf.data.data() + inputView.byteOffset + inputAcc.byteOffset);
        sampler.inputTimes.assign(times, times + inputAcc.count);
        
        if (!sampler.inputTimes.empty()) {
            ar.duration = std::max(ar.duration, sampler.inputTimes.back());
        }

        const auto &outputAcc = model.accessors[gltfSampler.output];
        const auto &outputView = model.bufferViews[outputAcc.bufferView];
        const auto &outputBuf = model.buffers[outputView.buffer];
        const float *vals = (const float *)(outputBuf.data.data() + outputView.byteOffset + outputAcc.byteOffset);
        
        if (outputAcc.type == TINYGLTF_TYPE_VEC3) {
            for (size_t v = 0; v < outputAcc.count; v++) {
                sampler.outputValues.push_back(simd_make_float4(vals[v*3], vals[v*3+1], vals[v*3+2], 0.0f));
            }
        } else if (outputAcc.type == TINYGLTF_TYPE_VEC4) {
            for (size_t v = 0; v < outputAcc.count; v++) {
                sampler.outputValues.push_back(simd_make_float4(vals[v*4], vals[v*4+1], vals[v*4+2], vals[v*4+3]));
            }
        }
        
        if (gltfSampler.interpolation == "STEP") sampler.interpolation = AnimationInterpolation::Step;
        else if (gltfSampler.interpolation == "CUBICSPLINE") sampler.interpolation = AnimationInterpolation::CubicSpline;
        else sampler.interpolation = AnimationInterpolation::Linear;

        ar.samplers.push_back(sampler);
    }

    for (const auto &gltfChannel : gltfAnim.channels) {
        if (nodeMap.count(gltfChannel.target_node)) {
            AnimationChannel channel;
            channel.targetEntity = nodeMap[gltfChannel.target_node];
            channel.samplerIndex = gltfChannel.sampler;
            
            if (gltfChannel.target_path == "translation") channel.targetPath = AnimationPath::Translation;
            else if (gltfChannel.target_path == "rotation") channel.targetPath = AnimationPath::Rotation;
            else if (gltfChannel.target_path == "scale") channel.targetPath = AnimationPath::Scale;
            else continue;
            
            ar.channels.push_back(channel);
        }
    }
    scene->animations.push_back(std::move(ar));
  }

  // Запускаем все анимации одновременно
  for (int i = 0; i < (int)scene->animations.size(); i++) {
      entt::entity playerEntity = registry.create();
      registry.emplace<NameComponent>(playerEntity, NameComponent{"AnimPlayer_" + std::to_string(i)});
      registry.emplace<AnimationPlayerComponent>(playerEntity, AnimationPlayerComponent{i});
  }

  return scene;
}
