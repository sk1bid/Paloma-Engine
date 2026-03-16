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
#include "ResourceManager.hpp"
#include "cgltf.h"
#include <iostream>
#include <set>
#include <chrono>
#include <sstream>
#include <map>

// Helper for timing
struct Timer {
    std::chrono::high_resolution_clock::time_point start;
    Timer() { start = std::chrono::high_resolution_clock::now(); }
    double elapsedMs() {
        auto now = std::chrono::high_resolution_clock::now();
        return std::chrono::duration<double, std::milli>(now - start).count();
    }
};

// Helper: cgltf matrix -> simd_float4x4
static simd_float4x4 toSimdMatrix(const cgltf_float m[16]) {
    simd_float4x4 result;
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            result.columns[col][row] = m[col * 4 + row];
        }
    }
    return result;
}

Paloma::MeshHandle GLTFLoader::loadInto(entt::registry &registry, const std::string &path, MTL::Device *pDevice, simd_float3 offset, simd_float3 scale, const std::string& namePrefix) {
    if (path.empty()) return Paloma::MeshHandle{0};
    
    if (!registry.ctx().contains<SceneResourceContext>()) {
        registry.ctx().emplace<SceneResourceContext>();
    }
    auto& ctx = registry.ctx().get<SceneResourceContext>();

    if (!registry.ctx().contains<SceneMetadata>()) {
        registry.ctx().emplace<SceneMetadata>();
    }
    auto& meta = registry.ctx().get<SceneMetadata>();
    
    Timer totalTimer;
    std::stringstream log;
    log << "\n=== [GLTFLoader] Loading: " << path << " (Offset: [" << offset.x << "," << offset.y << "," << offset.z << "], Scale: [" << scale.x << "]) ===\n";

    cgltf_options options = {};
    cgltf_data* data = nullptr;

    Timer parseTimer;
    cgltf_result result = cgltf_parse_file(&options, path.c_str(), &data);
    if (result != cgltf_result_success) {
        std::cerr << "cgltf parse error: " << result << " for path: " << path << std::endl;
        return Paloma::MeshHandle{0};
    }

    // Вычисляем базовый путь для загрузки внешних ресурсов
    std::string basePath = "";
    size_t lastSlash = path.find_last_of("/\\");
    if (lastSlash != std::string::npos) basePath = path.substr(0, lastSlash + 1);

    result = cgltf_load_buffers(&options, data, path.c_str());
    if (result != cgltf_result_success) {
        std::cerr << "cgltf buffer load error: " << result << std::endl;
        cgltf_free(data);
        return Paloma::MeshHandle{0};
    }
    log << "  - cgltf parsing & buffer load: " << parseTimer.elapsedMs() << "ms\n";

    // Determine linear vs sRGB textures
    std::set<const cgltf_texture*> linearTextures;
    for (size_t i = 0; i < data->materials_count; ++i) {
        const auto& m = data->materials[i];
        if (m.has_pbr_metallic_roughness) {
            if (m.pbr_metallic_roughness.metallic_roughness_texture.texture)
                linearTextures.insert(m.pbr_metallic_roughness.metallic_roughness_texture.texture);
        }
        if (m.normal_texture.texture) linearTextures.insert(m.normal_texture.texture);
        if (m.occlusion_texture.texture) linearTextures.insert(m.occlusion_texture.texture);
    }

    // Load textures
    Timer textureTimer;
    std::vector<Paloma::TextureHandle> textures;
    textures.reserve(data->textures_count);

    for (size_t i = 0; i < data->textures_count; ++i) {
        const auto& gltfTex = data->textures[i];
        const auto* image = gltfTex.image;
        if (!image) { textures.push_back(Paloma::TextureHandle{0}); continue; }

        bool isLinear = linearTextures.count(&gltfTex) > 0;
        Paloma::TextureHandle handle{0};

        if (image->buffer_view) {
            // Случай А: Встроенная текстура (embedded)
            const uint8_t* imageData = (const uint8_t*)image->buffer_view->buffer->data + image->buffer_view->offset;
            size_t imageSize = image->buffer_view->size;
            
            // Используем URI как ключ кэша, если он есть
            std::string cacheKey = image->uri ? image->uri : "";
            handle = Paloma::ResourceManager::Get().LoadTextureFromMemory(imageData, imageSize, !isLinear, cacheKey);
        } else if (image->uri) {
            // Случай Б: Внешняя текстура (файл рядом)
            std::string fullPath = basePath + image->uri;
            handle = Paloma::ResourceManager::Get().LoadTexture(fullPath, !isLinear);
        }

        textures.push_back(handle);
    }
    log << "  - Texture creation (via ResourceManager): " << textureTimer.elapsedMs() << "ms\n";

    // Load materials
    Timer materialTimer;
    std::vector<Paloma::MaterialHandle> materials;
    for (size_t i = 0; i < data->materials_count; i++) {
    	const auto &gltfMat = data->materials[i];
		auto mat = std::make_shared<Material>();
		if (gltfMat.name) mat->name = NS::RetainPtr(NS::String::string(gltfMat.name, NS::UTF8StringEncoding));

		if (gltfMat.has_pbr_metallic_roughness) {
			const auto& pbr = gltfMat.pbr_metallic_roughness;
			mat->baseColor.factor = {pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2]};
			mat->metalness.factor = pbr.metallic_factor; mat->roughness.factor = pbr.roughness_factor;
			if (pbr.base_color_texture.texture) { int idx = (int)cgltf_texture_index(data, pbr.base_color_texture.texture); if (idx >= 0) mat->baseColor.texture = textures[idx]; }
			if (pbr.metallic_roughness_texture.texture) { int idx = (int)cgltf_texture_index(data, pbr.metallic_roughness_texture.texture); if (idx >= 0) { mat->metalness.texture = textures[idx]; mat->roughness.texture = textures[idx]; } }
		}

		if (gltfMat.normal_texture.texture) { int idx = (int)cgltf_texture_index(data, gltfMat.normal_texture.texture); if (idx >= 0) { mat->normal.texture = textures[idx]; mat->normal.factor = gltfMat.normal_texture.scale; } }
		mat->emissive.factor = {gltfMat.emissive_factor[0], gltfMat.emissive_factor[1], gltfMat.emissive_factor[2]};
		if (gltfMat.emissive_texture.texture) { int idx = (int)cgltf_texture_index(data, gltfMat.emissive_texture.texture); if (idx >= 0) mat->emissive.texture = textures[idx]; }
		if (gltfMat.occlusion_texture.texture) { int idx = (int)cgltf_texture_index(data, gltfMat.occlusion_texture.texture); if (idx >= 0) { mat->occlusion.texture = textures[idx]; mat->occlusion.factor = gltfMat.occlusion_texture.scale; } }
		if (gltfMat.alpha_mode == cgltf_alpha_mode_mask) { mat->alphaMode = AlphaMode::Mask; mat->alphaThreshold = gltfMat.alpha_cutoff; }
		else if (gltfMat.alpha_mode == cgltf_alpha_mode_blend) mat->alphaMode = AlphaMode::Blend;
		
		materials.push_back(Paloma::ResourceManager::Get().RegisterMaterial(mat));
	}
    log << "  - Materials processing: " << materialTimer.elapsedMs() << "ms\n";

    // Load meshes
    Timer meshTimer;
    Material defaultMat; defaultMat.baseColor.factor = {0.8f, 0.8f, 0.8f}; defaultMat.metalness.factor = 0.0f; defaultMat.roughness.factor = 0.5f;
    std::vector<Paloma::MeshHandle> meshes;
    for (size_t i = 0; i < data->meshes_count; ++i) {
        const auto& gltfMesh = data->meshes[i];
        auto mesh = std::make_shared<Mesh>();
        if (gltfMesh.name) mesh->name = namePrefix + gltfMesh.name;

        std::map<const cgltf_material*, int> matMap;

        for (size_t pIdx = 0; pIdx < gltfMesh.primitives_count; ++pIdx) {
            const auto& primitive = gltfMesh.primitives[pIdx];
            const cgltf_accessor *posAcc = nullptr, *normAcc = nullptr, *tanAcc = nullptr, *uv0Acc = nullptr, *jointsAcc = nullptr, *weightsAcc = nullptr;
            for (size_t a = 0; a < primitive.attributes_count; ++a) {
                const auto& attr = primitive.attributes[a];
                if (attr.type == cgltf_attribute_type_position) posAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_normal) normAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_tangent) tanAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_texcoord) uv0Acc = attr.data;
                else if (attr.type == cgltf_attribute_type_joints) jointsAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_weights) weightsAcc = attr.data;
            }

            if (!posAcc) continue;
            mesh->vertexCount = posAcc->count;

            VertexFormat format;
            format.positionOffset = 0; format.normalOffset = normAcc ? 16 : UINT32_MAX; format.tangentOffset = tanAcc ? 32 : UINT32_MAX;
            format.texCoord0Offset = uv0Acc ? 48 : UINT32_MAX; format.jointsOffset = jointsAcc ? 56 : UINT32_MAX;
            format.weightsOffset = weightsAcc ? 64 : UINT32_MAX; format.stride = (jointsAcc || weightsAcc) ? 80 : 56;
            mesh->vertexFormat = format;

            size_t bufferSize = mesh->vertexCount * format.stride;
            auto vertexBuffer = pDevice->newBuffer(bufferSize, MTL::ResourceStorageModeShared);
            uint8_t *vertexData = (uint8_t *)vertexBuffer->contents();

            for (size_t v = 0; v < mesh->vertexCount; ++v) {
                uint8_t *vPtr = vertexData + v * format.stride;
                cgltf_accessor_read_float(posAcc, v, (float*)vPtr, 3); ((float*)vPtr)[3] = 1.0f;
                if (normAcc) cgltf_accessor_read_float(normAcc, v, (float*)(vPtr + 16), 3);
                if (tanAcc) cgltf_accessor_read_float(tanAcc, v, (float*)(vPtr + 32), 4);
                if (uv0Acc) { float uv[2]; cgltf_accessor_read_float(uv0Acc, v, uv, 2); ((float*)(vPtr + 48))[0] = uv[0]; ((float*)(vPtr + 48))[1] = 1.0f - uv[1]; }
                if (jointsAcc) { uint32_t j[4]; cgltf_accessor_read_uint(jointsAcc, v, j, 4); uint16_t* dstJ = (uint16_t*)(vPtr + 56); for (int k=0; k<4; ++k) dstJ[k] = (uint16_t)j[k]; }
                if (weightsAcc) cgltf_accessor_read_float(weightsAcc, v, (float*)(vPtr + 64), 4);
            }

            // Буферы теперь регистрируются в ResourceManager через RegisterMesh
            mesh->vertexBuffers.push_back({vertexBuffer, 0, bufferSize});

            if (primitive.indices) {
                size_t idxCount = primitive.indices->count;
                size_t idxSize = idxCount * (primitive.indices->component_type == cgltf_component_type_r_16u ? 2 : 4);
                auto indexBuffer = pDevice->newBuffer(idxSize, MTL::ResourceStorageModeShared);
                for (size_t idx = 0; idx < idxCount; ++idx) {
                    uint32_t val = (uint32_t)cgltf_accessor_read_index(primitive.indices, idx);
                    if (primitive.indices->component_type == cgltf_component_type_r_16u) ((uint16_t*)indexBuffer->contents())[idx] = (uint16_t)val;
                    else ((uint32_t*)indexBuffer->contents())[idx] = val;
                }
                
                MTL::IndexType indexType = (primitive.indices->component_type == cgltf_component_type_r_16u) ? MTL::IndexTypeUInt16 : MTL::IndexTypeUInt32;

                int localMatIndex = -1;
                if (primitive.material) {
                    if (matMap.count(primitive.material)) localMatIndex = matMap[primitive.material];
                    else {
                        localMatIndex = (int)mesh->materials.size();
                        matMap[primitive.material] = localMatIndex;
						int globalIdx = (int)cgltf_material_index(data, primitive.material);
						if (globalIdx >= 0 && globalIdx < (int)materials.size()) {
							mesh->materials.push_back(materials[globalIdx]);
						} else {
							mesh->materials.push_back(Paloma::ResourceManager::Get().RegisterMaterial(std::make_shared<Material>(defaultMat)));
						}
					}
				} else {
					localMatIndex = (int)mesh->materials.size();
					mesh->materials.push_back(Paloma::ResourceManager::Get().RegisterMaterial(std::make_shared<Material>(defaultMat)));
				}
                mesh->submeshes.push_back(Submesh(MTL::PrimitiveTypeTriangle, {indexBuffer, 0, idxSize}, indexType, (uint32_t)idxCount, localMatIndex));
            }
        }
        
        // Регистрируем меш и получаем хендл
        auto handle = Paloma::ResourceManager::Get().RegisterMesh(mesh);
        meshes.push_back(handle);
    }
    log << "  - Meshes processed (and registered): " << meshTimer.elapsedMs() << "ms\n";

    // Load Ozz skins & animations
    Timer animTimer;
    std::vector<OzzSkinData> ozzSkinDatas;
    for (size_t i = 0; i < data->skins_count; i++) {
        OzzSkinData sd = OzzRuntimeBuilder::buildSkeleton(data, (int)i);
        if (sd.skeleton.IsValid()) {
            for (size_t a = 0; a < data->animations_count; a++) {
                auto animHandle = OzzRuntimeBuilder::buildAnimation(data, (int)a, sd.skeleton, sd.nodeToJoint, sd.nameToJoint);
                if (animHandle.IsValid()) sd.animations.push_back(animHandle);
            }
            ozzSkinDatas.push_back(std::move(sd));
        }
    }

    // Load Universal Node Animations (TRS)
    size_t animBaseIndex = ctx.animations.size();
    for (size_t i = 0; i < data->animations_count; ++i) {
        const auto& gltfAnim = data->animations[i];
        AnimationResource anim;
        anim.name = namePrefix + (gltfAnim.name ? gltfAnim.name : "Animation_" + std::to_string(i));

        for (size_t sIdx = 0; sIdx < gltfAnim.samplers_count; ++sIdx) {
            const auto& gltfSampler = gltfAnim.samplers[sIdx];
            AnimationSampler sampler;
            sampler.inputTimes.resize(gltfSampler.input->count);
            for (size_t t = 0; t < gltfSampler.input->count; ++t) {
                cgltf_accessor_read_float(gltfSampler.input, t, &sampler.inputTimes[t], 1);
            }
            if (!sampler.inputTimes.empty()) anim.duration = std::max(anim.duration, sampler.inputTimes.back());
            sampler.outputValues.resize(gltfSampler.output->count);
            for (size_t v = 0; v < gltfSampler.output->count; ++v) {
                float raw[4] = {0,0,0,1};
                cgltf_accessor_read_float(gltfSampler.output, v, raw, cgltf_num_components(gltfSampler.output->type));
                sampler.outputValues[v] = {raw[0], raw[1], raw[2], raw[3]};
            }
            anim.samplers.push_back(sampler);
        }

        for (size_t cIdx = 0; cIdx < gltfAnim.channels_count; ++cIdx) {
            const auto& gltfChannel = gltfAnim.channels[cIdx];
            if (!gltfChannel.target_node) continue;
            AnimationChannel channel;
            channel.samplerIndex = (int)cgltf_animation_sampler_index(&gltfAnim, gltfChannel.sampler);
            anim.channels.push_back(channel);
        }
        ctx.animations.push_back(anim);
    }

    // Model Root Entity
    entt::entity modelRoot = registry.create();
    registry.emplace<NameComponent>(modelRoot, NameComponent{namePrefix.empty() ? "ModelRoot" : namePrefix});
    TransformComponent rootTC; rootTC.position = offset; rootTC.scale = scale; rootTC.isDirty = true;
    registry.emplace<TransformComponent>(modelRoot, rootTC);
    registry.emplace<WorldTransformComponent>(modelRoot);
    registry.emplace<HierarchyComponent>(modelRoot);
    
    if (meta.rootEntity == entt::null) {
        meta.rootEntity = registry.create();
        registry.emplace<NameComponent>(meta.rootEntity, NameComponent{"SceneRoot"});
        registry.emplace<TransformComponent>(meta.rootEntity, TransformComponent{});
        registry.emplace<WorldTransformComponent>(meta.rootEntity);
        registry.emplace<HierarchyComponent>(meta.rootEntity);
    }
    
    auto& globalRootHierarchy = registry.get<HierarchyComponent>(meta.rootEntity);
    globalRootHierarchy.children.push_back(modelRoot);
    registry.get<HierarchyComponent>(modelRoot).parent = meta.rootEntity;

    std::map<const cgltf_node*, entt::entity> nodeMap;
    for (size_t i = 0; i < data->nodes_count; ++i) {
        const auto& node = data->nodes[i];
        entt::entity entity = registry.create();
        nodeMap[&node] = entity;
        registry.emplace<NameComponent>(entity, NameComponent{namePrefix + (node.name ? node.name : "Node")});

        TransformComponent tc; tc.scale = {1.0f, 1.0f, 1.0f};
        if (node.has_matrix) { tc.local = toSimdMatrix(node.matrix); tc.isDirty = false; }
        else {
            if (node.has_translation) tc.position = {node.translation[0], node.translation[1], node.translation[2]};
            if (node.has_rotation) tc.rotation = simd_quaternion(node.rotation[0], node.rotation[1], node.rotation[2], node.rotation[3]);
            if (node.has_scale) tc.scale = {node.scale[0], node.scale[1], node.scale[2]};
            tc.isDirty = true;
        }
        registry.emplace<TransformComponent>(entity, tc);
        registry.emplace<WorldTransformComponent>(entity);
        registry.emplace<HierarchyComponent>(entity);

        if (node.mesh) {
            int idx = (int)cgltf_mesh_index(data, node.mesh);
            if (idx >= 0 && (size_t)idx < meshes.size()) {
                auto meshHandle = meshes[idx];
                auto* mesh = Paloma::ResourceManager::Get().GetMesh(meshHandle);
                registry.emplace<MeshComponent>(entity, MeshComponent{meshHandle});
                if (node.skin) {
                    int skinIdx = (int)cgltf_skin_index(data, node.skin);
                    if (skinIdx < (int)ozzSkinDatas.size()) {
                        auto &sd = ozzSkinDatas[skinIdx];
                        mesh->jointNames.clear(); mesh->inverseBindMatrices.clear();
                        for (size_t j = 0; j < data->skins[skinIdx].joints_count; j++) {
                            const auto* jointNode = data->skins[skinIdx].joints[j];
                            mesh->jointNames.push_back(jointNode->name ? jointNode->name : "joint");
                        }
                        if (data->skins[skinIdx].inverse_bind_matrices) {
                            for (size_t j = 0; j < data->skins[skinIdx].joints_count; j++) {
                                simd_float4x4 ibm;
                                cgltf_accessor_read_float(data->skins[skinIdx].inverse_bind_matrices, j, (float*)&ibm, 16);
                                mesh->inverseBindMatrices.push_back(ibm);
                            }
                        }
                        registry.emplace<SkeletonComponent>(entity, SkeletonComponent{sd.skeleton, nullptr});
                        if (!sd.animations.empty()) {
                            auto &animator = registry.emplace<AnimatorComponent>(entity);
                            animator.player.init(sd.skeleton); 
                            
                            Paloma::AnimationHandle bestAnim = sd.animations[0];
                            float maxDur = 0;
                            if (auto* pA = Paloma::ResourceManager::Get().GetAnimation(bestAnim)) maxDur = pA->duration();

                            for (auto& a : sd.animations) {
                                if (auto* pA = Paloma::ResourceManager::Get().GetAnimation(a)) {
                                    if (pA->duration() > maxDur) {
                                        maxDur = pA->duration();
                                        bestAnim = a;
                                    }
                                }
                            }
                            animator.animation = bestAnim; 
                            animator.player.play(animator.animation, true);
                        }
                    }
                }
            }
        }
        if (node.camera) {
            CameraComponent cc;
            if (node.camera->type == cgltf_camera_type_perspective) { cc.isPerspective = true; cc.fov = node.camera->data.perspective.yfov * (180.0f / 3.1415926535f); cc.nearZ = node.camera->data.perspective.znear; cc.farZ = node.camera->data.perspective.zfar > 0 ? node.camera->data.perspective.zfar : 1000.0f; }
            else { cc.isPerspective = false; cc.nearZ = node.camera->data.orthographic.znear; cc.farZ = node.camera->data.orthographic.zfar; }
            registry.emplace<CameraComponent>(entity, cc);
            }
            }

            for (size_t i = 0; i < data->nodes_count; ++i) {
        const auto& node = data->nodes[i];
        auto entity = nodeMap[&node];
        auto &hierarchy = registry.get<HierarchyComponent>(entity);
        for (size_t c = 0; c < node.children_count; ++c) {
            auto childEnt = nodeMap[node.children[c]];
            hierarchy.children.push_back(childEnt);
            registry.get<HierarchyComponent>(childEnt).parent = entity;
        }
    }

    const cgltf_scene* gltfScene = data->scene ? data->scene : (data->scenes_count > 0 ? &data->scenes[0] : nullptr);
    if (gltfScene) {
        auto& modelRootHierarchy = registry.get<HierarchyComponent>(modelRoot);
        for (size_t i = 0; i < gltfScene->nodes_count; ++i) {
            auto entity = nodeMap[gltfScene->nodes[i]];
            modelRootHierarchy.children.push_back(entity);
            registry.get<HierarchyComponent>(entity).parent = modelRoot;
        }
    }

    // Finalize Universal Animations
    for (size_t i = 0; i < data->animations_count; ++i) {
        const auto& gltfAnim = data->animations[i];
        auto &sceneAnim = ctx.animations[animBaseIndex + i];
        for (size_t cIdx = 0; cIdx < gltfAnim.channels_count; ++cIdx) {
            const auto& gltfChannel = gltfAnim.channels[cIdx];
            if (!gltfChannel.target_node) continue;
            auto &channel = sceneAnim.channels[cIdx];
            if (nodeMap.count(gltfChannel.target_node)) {
                channel.targetEntity = nodeMap[gltfChannel.target_node];
                if (gltfChannel.target_path == cgltf_animation_path_type_translation) channel.targetPath = AnimationPath::Translation;
                else if (gltfChannel.target_path == cgltf_animation_path_type_rotation) channel.targetPath = AnimationPath::Rotation;
                else if (gltfChannel.target_path == cgltf_animation_path_type_scale) channel.targetPath = AnimationPath::Scale;
            }
        }
    }

    if (data->animations_count > 0) {
        auto& player = registry.emplace<AnimationPlayerComponent>(modelRoot);
        player.animationIndex = (int)animBaseIndex;
        player.isPlaying = true;
        player.loop = true;
    }

    log << "  - Animations & ECS setup: " << animTimer.elapsedMs() << "ms\n";
    log << "  - TOTAL Loader Time: " << totalTimer.elapsedMs() << "ms\n";
    log << "=======================================\n";
    std::cout << log.str();

    cgltf_free(data);

    if (!meshes.empty()) return meshes[0];
    return Paloma::MeshHandle{0};
}
