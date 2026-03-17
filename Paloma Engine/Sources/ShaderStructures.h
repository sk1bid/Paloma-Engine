//
// Copyright 2025 Warren Moore
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//

#pragma once
#include <simd/simd.h>

#ifndef __METAL__
#include "Metal/Metal.hpp"
#include "Engine/Handle.hpp"
#include <vector>
#endif

#ifndef __METAL__
// Структура для передачи команды отрисовки от систем движка к рендереру.
// Доступна только в C++ коде.
struct RenderCommand {
    NS::SharedPtr<MTL::RenderPipelineState> pPSO; 
    Paloma::MeshHandle mesh; 
    Paloma::MaterialHandle material;
    uint32_t materialIndex = 0;

    uint32_t indexCount;
    uint32_t indexOffset; // Смещение внутри буфера индексов (в байтах)
    MTL::IndexType indexType;
    MTL::PrimitiveType primitiveType;

    float viewDepth; 

    simd_float4x4 worldMatrix;
    uint32_t skinningBufferOffset = 0;
    bool hasSkinning = false;

    // Вспомогательные адреса (могут быть заданы вручную для спец-эффектов, 
    // но по умолчанию Renderer заполнит их из меша/материала)
    MTL::GPUAddress vertexBufferAddress = 0;
    MTL::GPUAddress indexBufferAddress = 0;
    MTL::GPUAddress materialBufferAddress = 0; 
};

struct DebugVertex {
    simd_float3 position;
    simd_float4 color;
};
#endif

typedef struct {
  simd_float4x4 viewMatrix;
  simd_float4x4 projectionMatrix;
  simd_float4x4 viewProjectionMatrix;
  simd_float3x3 environmentRotation;
  float environmentIntensity;
  unsigned int specularEnvironmentMipCount;
  simd_float3 cameraPosition; // world space
  unsigned int activeLightCount;
} FrameConstants;

typedef struct {
  simd_float4x4 modelMatrix;
  simd_float3x3 normalMatrix;
  unsigned int skinningBufferOffset; // Index of the first matrix in the global
                                     // skinning buffer
  unsigned int _padding[3];
} InstanceConstants;

typedef struct {
  simd_float3 position;
  simd_float3 direction;
  simd_float3 color;
  float intensity;
  float range;
  float innerConeCos;
  float outerConeCos;
  unsigned int type;
} Light;

typedef struct {
  simd_float4 baseColorFactor;
  float opacityFactor;
  float normalScale;
  float occlusionStrength;
  float metallicFactor;
  float roughnessFactor;
  simd_float3 emissiveFactor;
  float alphaCutoff;
} MaterialConstants;

typedef struct {
  MaterialConstants constants;
#ifdef __METAL__
  metal::texture2d<float> baseColorTexture;
  metal::texture2d<float> normalTexture;
  metal::texture2d<float> emissiveTexture;
  metal::texture2d<float> occlusionTexture;
  metal::texture2d<float> metalnessTexture;
  metal::texture2d<float> roughnessTexture;
  metal::texture2d<float> opacityTexture;
#else
  MTL::ResourceID baseColorTexture;
  MTL::ResourceID normalTexture;
  MTL::ResourceID emissiveTexture;
  MTL::ResourceID occlusionTexture;
  MTL::ResourceID metalnessTexture;
  MTL::ResourceID roughnessTexture;
  MTL::ResourceID opacityTexture;
#endif
} MaterialArguments;

#define MAX_JOINTS 256

typedef struct {
  simd_float4x4 jointMatrices[MAX_JOINTS];
  unsigned int jointCount;
  unsigned int _padding[3];
} SkinningConstants;

enum {
  vertexBuffer0,
  vertexBuffer1,
  vertexBuffer2,
  vertexBuffer3,
  vertexBufferFrameConstants,
  vertexBufferInstanceConstants,
  vertexBufferSkinning,
  vertexBuffer4,

  VertexBufferCount // Keep last
};

enum {
  fragmentBufferFrameConstants,
  fragmentBufferLights,
  fragmentBufferMaterial,
  fragmentBufferInstanceConstants,

  FragmentBufferCount // Keep last
};

enum {
  fragmentTextureDiffuseEnvironment,
  fragmentTextureSpecularEnvironment,
  fragmentTextureGGXLookup,

  FragmentTextureCount // Keep last
};
