//
//  Renderer.cpp
//  Paloma Engine
//
//  Created by Artem on 20.01.2026.
//
#include "Renderer.hpp"
#include "GLTFLoader.hpp"
#include "Components.hpp"
#include "ImageBasedLight.hpp"
#include "ShaderStructures.h"
#include "Systems.hpp"
#include <algorithm>
#include <cstdio>
#include <chrono>
#include <sstream>

extern "C" double CACurrentMediaTime();

struct Timer {
    std::chrono::high_resolution_clock::time_point start;
    Timer() { start = std::chrono::high_resolution_clock::now(); }
    double elapsedMs() {
        auto now = std::chrono::high_resolution_clock::now();
        return std::chrono::duration<double, std::milli>(now - start).count();
    }
};

struct DrawCall {
  std::shared_ptr<Mesh> mesh;
  const Submesh *submesh;
  Material *material;
  matrix_float4x4 modelTransform;
  simd_float3 modelViewPosition;
  entt::entity entity;
};

RendererInterface *CreateRenderer(MTL::Device *pDevice) {
  if (pDevice->supportsFamily(MTL::GPUFamilyMetal4)) {

    return new Metal4Renderer(pDevice);
  } else {

    exit(0);
  }
}

Metal4Renderer::Metal4Renderer(MTL::Device *pDevice)
    : _pDevice(NS::RetainPtr(pDevice)), _pScene(std::make_shared<Scene>()), _pPhysicsSystem(std::make_unique<Paloma::PhysicsSystem>()) {
  _pPhysicsSystem->Init();

  ImGui_ImplMetal4_Init(_pDevice.get());

  _colorPixelFormat = MTL::PixelFormatBGRA8Unorm_sRGB;
  _depthStencilPixelFormat = MTL::PixelFormatDepth32Float;

  _pCommandQueue = NS::TransferPtr(_pDevice->newMTL4CommandQueue());
  _pCommandBuffer = NS::TransferPtr(_pDevice->newCommandBuffer());

  for (int i = 0; i < kMaxFramesInFlight; i++) {
    _pCommandAllocators.push_back(
        NS::TransferPtr(_pDevice->newCommandAllocator()));
  }

  const uint32_t sampleCounts[] = {8, 4, 2, 1}; // for MSAA
  _rasterSampleCount = 1;                       // default - no MSAA

  for (uint count : sampleCounts) {
    if (_pDevice->supportsTextureSampleCount(count)) {
      _rasterSampleCount = count;
      break; // choose max samle count on current GPU
    }
  }

  _pFrameCompletionEvent = NS::TransferPtr(_pDevice->newSharedEvent());

  _pLibrary = NS::TransferPtr(_pDevice->newDefaultLibrary());

  // -- Create Compiler --
  auto pCompilerDesc =
      NS::TransferPtr(MTL4::CompilerDescriptor::alloc()->init());
  NS::Error *pError = nullptr;

  _pCompiler =
      NS::TransferPtr(_pDevice->newCompiler(pCompilerDesc.get(), &pError));
  if (!_pCompiler) {

    assert(false);
  }

  // -- Create Residency Set --
  auto pResidencyDesc =
      NS::TransferPtr(MTL::ResidencySetDescriptor::alloc()->init());

  pResidencyDesc->setInitialCapacity(64);

  _pResidencySet =
      NS::TransferPtr(_pDevice->newResidencySet(pResidencyDesc.get(), &pError));
  if (!_pResidencySet) {

    assert(false);
  }

  // -- Create Argument Tables --
  auto argumentDescriptor =
      NS::TransferPtr(MTL4::ArgumentTableDescriptor::alloc()->init());
  argumentDescriptor->setMaxBufferBindCount(
      std::max((uint32_t)VertexBufferCount, (uint32_t)FragmentBufferCount));
  argumentDescriptor->setMaxTextureBindCount(FragmentTextureCount);

  _pVertexArgumentTable = NS::TransferPtr(
      _pDevice->newArgumentTable(argumentDescriptor.get(), &pError));
  if (!_pVertexArgumentTable) {

    assert(false);
  }
  _pFragmentArgumentTable = NS::TransferPtr(
      _pDevice->newArgumentTable(argumentDescriptor.get(), &pError));
  if (!_pFragmentArgumentTable) {

    assert(false);
  }

  for (int i = 0; i < kMaxFramesInFlight; i++) {
    _pConstantBuffers[i] = new RingBuffer(64 * 1024, _pDevice.get());
  }

  _pMaterialsBuffer = new RingBuffer(64 * 1024, _pDevice.get());

  // -- Register basic resources in residency set immediately --
  {
      std::vector<const MTL::Allocation *> initialAllocations;
      for (int i = 0; i < kMaxFramesInFlight; i++) {
          initialAllocations.push_back(reinterpret_cast<const MTL::Allocation *>(_pConstantBuffers[i]->getBuffer()));
      }
      initialAllocations.push_back(reinterpret_cast<const MTL::Allocation *>(_pMaterialsBuffer->getBuffer()));
      _pResidencySet->addAllocations(initialAllocations.data(), initialAllocations.size());
      _pCommandQueue->addResidencySet(_pResidencySet.get());
      _pResidencySet->commit();
  }

  _useSceneCamera = false;
  _currentSceneCameraIndex = 0;

  // -- Create Depth Stencil States --
  auto depthStencilDescriptor =
      NS::TransferPtr(MTL::DepthStencilDescriptor::alloc()->init());
  depthStencilDescriptor->setDepthWriteEnabled(true);
  depthStencilDescriptor->setDepthCompareFunction(MTL::CompareFunctionGreater);

  // -- Opaque and Mask (Example: rock and foliage) --
  _pDepthStencilStates[(uint32_t)AlphaMode::Opaque] = NS::TransferPtr(
      _pDevice->newDepthStencilState(depthStencilDescriptor.get()));
  _pDepthStencilStates[(uint32_t)AlphaMode::Mask] = NS::TransferPtr(
      _pDevice->newDepthStencilState(depthStencilDescriptor.get()));

  // -- Blend (Water, Glass..) --
  depthStencilDescriptor->setDepthWriteEnabled(false);
  _pDepthStencilStates[(uint32_t)AlphaMode::Blend] = NS::TransferPtr(
      _pDevice->newDepthStencilState(depthStencilDescriptor.get()));

  // -- Overlay (UI, Transitions) --
  depthStencilDescriptor->setDepthCompareFunction(MTL::CompareFunctionAlways);
  depthStencilDescriptor->setDepthWriteEnabled(false);
  _pDepthStencilStates[3] = NS::TransferPtr(
      _pDevice->newDepthStencilState(depthStencilDescriptor.get()));

  _pFrameCompletionEvent->setSignaledValue(_frameIndex);

  // -- Create Loading PSO --
  {
    auto pLoadingVert = NS::TransferPtr(_pLibrary->newFunction(NS::String::string("loading_vertex", NS::UTF8StringEncoding)));
    auto pLoadingFrag = NS::TransferPtr(_pLibrary->newFunction(NS::String::string("loading_fragment", NS::UTF8StringEncoding)));
    auto pLoadingDesc = NS::TransferPtr(MTL::RenderPipelineDescriptor::alloc()->init());
    pLoadingDesc->setVertexFunction(pLoadingVert.get());
    pLoadingDesc->setFragmentFunction(pLoadingFrag.get());
    pLoadingDesc->colorAttachments()->object(0)->setPixelFormat(_colorPixelFormat);
    pLoadingDesc->setDepthAttachmentPixelFormat(_depthStencilPixelFormat);
    pLoadingDesc->setRasterSampleCount(_rasterSampleCount);

    // Включаем смешивание для возможности плавного растворения (Fade Out)
    auto colorAttachment = pLoadingDesc->colorAttachments()->object(0);
    colorAttachment->setBlendingEnabled(true);
    colorAttachment->setSourceRGBBlendFactor(MTL::BlendFactorSourceAlpha);
    colorAttachment->setDestinationRGBBlendFactor(MTL::BlendFactorOneMinusSourceAlpha);
    colorAttachment->setRgbBlendOperation(MTL::BlendOperationAdd);
    colorAttachment->setSourceAlphaBlendFactor(MTL::BlendFactorSourceAlpha);
    colorAttachment->setDestinationAlphaBlendFactor(MTL::BlendFactorOneMinusSourceAlpha);
    colorAttachment->setAlphaBlendOperation(MTL::BlendOperationAdd);
    
    NS::Error* pError = nullptr;
    _pLoadingPSO = NS::TransferPtr(_pDevice->newRenderPipelineState(pLoadingDesc.get(), &pError));
  }

  dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0),
                 ^{
                   makeResources();
                 });
}

Metal4Renderer::~Metal4Renderer() {
    ImGui_ImplMetal4_Shutdown();
}

void Metal4Renderer::makeResources() {
  auto *pBundle = NS::Bundle::mainBundle();

  auto getPath = [&](const char* name, const char* ext) -> std::string {
      auto* pathNS = pBundle->pathForResource(NS::String::string(name, NS::UTF8StringEncoding),
                                              NS::String::string(ext, NS::UTF8StringEncoding));
      return pathNS ? pathNS->utf8String() : "";
  };

  std::string envPathStr = getPath("kloppenheim_06_4k", "hdr");
  if (envPathStr.empty()) return;

  _loadingProgress = 0.05f;
  _pScene.reset(new Scene());
  
  auto loadModel = [&](const char* name, simd_float3 pos, simd_float3 scale, const char* prefix, float progBase) {
      GLTFLoader::loadInto(_pScene.get(), getPath(name, "glb"), _pDevice.get(), pos, scale, prefix);
      _loadingProgress = progBase;
  };

  loadModel("bird", simd_make_float3(-8, 0, 0), simd_make_float3(1, 1, 1), "Bird_", 0.2f);
  loadModel("CesiumMan", simd_make_float3(-4, 0, 0), simd_make_float3(1, 1, 1), "Cesium_", 0.4f);
  loadModel("ham", simd_make_float3(0, 0, 0), simd_make_float3(5, 5, 5), "Ham_", 0.6f);
  loadModel("drummer", simd_make_float3(4, 0, 0), simd_make_float3(5, 5, 5), "Drummer_", 0.8f);
  loadModel("DamagedHelmet", simd_make_float3(8, 0, 0), simd_make_float3(1, 1, 1), "Helmet_", 0.9f);

  // Create triple-buffered skinning constants (initial capacity)
  _skinningConfiguredCapacity = 4096; // Increased for many models
  const size_t skinningBufferSize = _skinningConfiguredCapacity * sizeof(simd_float4x4);
  for (int i = 0; i < kMaxFramesInFlight; i++) {
    _pSkinningBuffers.push_back(NS::TransferPtr(_pDevice->newBuffer(
        skinningBufferSize, MTL::ResourceStorageModeShared)));
  }

  Timer iblTimer;
  ImageBasedLight::generateImageBasedLight(
      envPathStr, _pDevice.get(),
      [this, iblTimer](ImageBasedLight *pLight, NS::Error *pError) mutable {
        if (pError) return;
        
        _pScene->pLightingEnvironment = pLight;
        if (_pScene->pLightingEnvironment) _pScene->pLightingEnvironment->intensity = 3.0f;

        _pScene->lights.push_back(Light());

        // Настройка PSO и материалов для всех сущностей в объединенной сцене
        auto view = _pScene->registry.view<MeshComponent>();
        for (auto [entity, meshComp] : view.each()) {
          auto &mesh = meshComp.mesh;
          if (!mesh) continue;

          if (_pScene->registry.all_of<SkeletonComponent>(entity)) {
            auto &skel = _pScene->registry.get<SkeletonComponent>(entity);
            buildJointMapping(mesh.get(), skel.pSkeleton);
          }

          for (auto &material : mesh->materials) {
            material.pRenderPipelineState = makePipelineState(mesh.get(), &material);

            MaterialConstants constants;
            constants.opacityFactor = material.opacity.factor;
            constants.baseColorFactor = {material.baseColor.factor.x, material.baseColor.factor.y, material.baseColor.factor.z, 1.0f};
            constants.metallicFactor = material.metalness.factor;
            constants.roughnessFactor = material.roughness.factor;
            constants.emissiveFactor = material.emissive.factor;
            constants.alphaCutoff = material.alphaThreshold;
            constants.normalScale = material.normal.factor;
            constants.occlusionStrength = material.occlusion.factor;
            
            MaterialArguments args;
            args.constants = constants;
            auto getID = [](const NS::SharedPtr<MTL::Texture> &t) { return t ? t->gpuResourceID() : MTL::ResourceID{0}; };
            args.baseColorTexture = getID(material.baseColor.pTexture);
            args.normalTexture = getID(material.normal.pTexture);
            args.emissiveTexture = getID(material.emissive.pTexture);
            args.roughnessTexture = getID(material.roughness.pTexture);
            args.metalnessTexture = getID(material.metalness.pTexture);
            args.occlusionTexture = getID(material.occlusion.pTexture);
            args.opacityTexture = getID(material.opacity.pTexture);
            
            if (_pMaterialsBuffer) material.bufferView = _pMaterialsBuffer->copy(args);
          }
        }

        _camera.position = {0, 2, 20}; // Further back to see all 5 models
        _camera.nearZ = 0.01f;
        _camera.farZ = 500.0f;
        _flyCamera.lookAt({0, 0, 0});

        makeSceneResourcesResident(_pScene.get());
        _hasPreparedResources = true;
      });
}

void Metal4Renderer::makeSceneResourcesResident(Scene *scene) {
  const auto &sceneResources = scene->getResources();
  if (!sceneResources.empty()) {
    std::vector<const MTL::Allocation *> allocations;
    allocations.reserve(sceneResources.size());
    for (const auto &res : sceneResources) {

      allocations.push_back(
          reinterpret_cast<const MTL::Allocation *>(res.get()));
    }
    _pResidencySet->addAllocations(allocations.data(), allocations.size());
  }

  std::vector<const MTL::Allocation *> constantAllocations;
  constantAllocations.reserve(kMaxFramesInFlight);
  for (int i = 0; i < kMaxFramesInFlight; ++i) {
    if (_pConstantBuffers[i]) {
      constantAllocations.push_back(reinterpret_cast<const MTL::Allocation *>(
          _pConstantBuffers[i]->getBuffer()));
    }
  }
  _pResidencySet->addAllocations(constantAllocations.data(),
                                 constantAllocations.size());

  if (_pMaterialsBuffer) {
    _pResidencySet->addAllocation(reinterpret_cast<const MTL::Allocation *>(
        _pMaterialsBuffer->getBuffer()));
  }

  for (auto &buffer : _pSkinningBuffers) {
    if (buffer) {
      _pResidencySet->addAllocation(
          reinterpret_cast<const MTL::Allocation *>(buffer.get()));
    }
  }
  if (auto *light = scene->getLightingEnvironment()) {
    const MTL::Allocation *iblAllocations[3] = {
        reinterpret_cast<const MTL::Allocation *>(
            light->diffuseCubeTexture.get()),
        reinterpret_cast<const MTL::Allocation *>(
            light->specularCubeTexture.get()),
        reinterpret_cast<const MTL::Allocation *>(
            light->scaleAndBiasLookupTexture.get())};
    _pResidencySet->addAllocations(iblAllocations, 3);
  }

  _pCommandQueue->addResidencySet(_pResidencySet.get());
  _pResidencySet->commit();
}

NS::SharedPtr<MTL::RenderPipelineState>
Metal4Renderer::makePipelineState(Mesh *pMesh, Material *pMaterial) {
  // Используем vertexFormat вместо MDL::VertexDescriptor
  bool hasNormals = pMesh->vertexFormat.hasNormals();
  bool hasTangents = pMesh->vertexFormat.hasTangents();
  bool hasTexCoords0 = pMesh->vertexFormat.hasTexCoords0();
  bool hasTexCoords1 = pMesh->vertexFormat.hasTexCoords1();
  bool hasVertexColors = pMesh->vertexFormat.hasColors();
  bool hasBaseColorTexture = (pMaterial->baseColor.pTexture.get() != nullptr);
  bool hasEmissiveTexture = (pMaterial->emissive.pTexture.get() != nullptr);
  bool hasNormalTexture = (pMaterial->normal.pTexture.get() != nullptr);
  bool hasMetalnessTexture = (pMaterial->metalness.pTexture.get() != nullptr);
  bool hasRoughnessTexture = (pMaterial->roughness.pTexture.get() != nullptr);
  bool hasOcclusionTexture = (pMaterial->occlusion.pTexture.get() != nullptr);
  bool hasOpacityTexture = (pMaterial->opacity.pTexture.get() != nullptr);
  bool hasSkinning = pMesh->vertexFormat.hasSkinning();

  int baseColorUVSet = pMaterial->baseColor.mappingChannel;
  int emissiveUVSet = pMaterial->emissive.mappingChannel;
  int normalUVSet = pMaterial->normal.mappingChannel;
  int metalnessUVSet = pMaterial->metalness.mappingChannel;
  int roughnessUVSet = pMaterial->roughness.mappingChannel;
  int occlusionUVSet = pMaterial->occlusion.mappingChannel;
  int opacityUVSet = pMaterial->opacity.mappingChannel;

  bool useIBL = (_pScene->pLightingEnvironment != nullptr);

  uint32_t alphaMode = (uint32_t)pMaterial->alphaMode;
  NS::SharedPtr<MTL::FunctionConstantValues> functionConstants;
  functionConstants =
      NS::TransferPtr(MTL::FunctionConstantValues::alloc()->init());

  auto setBool = [&](bool val, const char *name) {
    functionConstants->setConstantValue(
        &val, MTL::DataTypeBool,
        NS::String::string(name, NS::UTF8StringEncoding));
  };
  auto setInt = [&](int val, const char *name) {
    functionConstants->setConstantValue(
        &val, MTL::DataTypeInt,
        NS::String::string(name, NS::UTF8StringEncoding));
  };
  auto setUInt = [&](uint32_t val, const char *name) {
    functionConstants->setConstantValue(
        &val, MTL::DataTypeUInt,
        NS::String::string(name, NS::UTF8StringEncoding));
  };
  setBool(hasNormals, "hasNormals");
  setBool(hasTangents, "hasTangents");
  setBool(hasTexCoords0, "hasTexCoords0");
  setBool(hasTexCoords1, "hasTexCoords1");
  setBool(hasSkinning, "hasSkinning");
  setBool(hasVertexColors, "hasColors");
  setBool(hasBaseColorTexture, "hasBaseColorMap");
  setInt(baseColorUVSet, "baseColorUVSet");
  setBool(hasEmissiveTexture, "hasEmissiveMap");
  setInt(emissiveUVSet, "emissiveUVSet");
  setBool(hasNormalTexture, "hasNormalMap");
  setInt(normalUVSet, "normalUVSet");
  setBool(hasMetalnessTexture, "hasMetalnessMap");
  setInt(metalnessUVSet, "metalnessUVSet");
  setBool(hasRoughnessTexture, "hasRoughnessMap");
  setInt(roughnessUVSet, "roughnessUVSet");
  setBool(hasOcclusionTexture, "hasOcclusionMap");
  setInt(occlusionUVSet, "occlusionUVSet");
  setBool(hasOpacityTexture, "hasOpacityMap");
  setInt(opacityUVSet, "opacityUVSet");
  setBool(useIBL, "useIBL");
  setUInt(alphaMode, "alphaMode");

  auto vertexFunction =
      NS::TransferPtr(MTL4::SpecializedFunctionDescriptor::alloc()->init());
  vertexFunction->setSpecializedName(
      NS::String::string("pbr_vertex", NS::UTF8StringEncoding));
  vertexFunction->setConstantValues(functionConstants.get());
  auto libVertexFunc =
      NS::TransferPtr(MTL4::LibraryFunctionDescriptor::alloc()->init());
  libVertexFunc->setLibrary(_pLibrary.get());
  libVertexFunc->setName(
      NS::String::string("pbr_vertex", NS::UTF8StringEncoding));
  vertexFunction->setFunctionDescriptor(libVertexFunc.get());

  auto fragmentFunction =
      NS::TransferPtr(MTL4::SpecializedFunctionDescriptor::alloc()->init());
  fragmentFunction->setSpecializedName(
      NS::String::string("pbr_fragment", NS::UTF8StringEncoding));
  fragmentFunction->setConstantValues(functionConstants.get());
  auto libFragmentFunc =
      NS::TransferPtr(MTL4::LibraryFunctionDescriptor::alloc()->init());
  libFragmentFunc->setLibrary(_pLibrary.get());
  libFragmentFunc->setName(
      NS::String::string("pbr_fragment", NS::UTF8StringEncoding));
  fragmentFunction->setFunctionDescriptor(libFragmentFunc.get());

  // Создаём vertex descriptor из vertexFormat
  auto vertexDescriptor =
      NS::TransferPtr(MTL::VertexDescriptor::alloc()->init());

  // Position (float4 at offset 0)
  vertexDescriptor->attributes()->object(0)->setFormat(MTL::VertexFormatFloat4);
  vertexDescriptor->attributes()->object(0)->setOffset(
      pMesh->vertexFormat.positionOffset);
  vertexDescriptor->attributes()->object(0)->setBufferIndex(0);

  // Normal (float3 at offset 16)
  if (hasNormals) {
    vertexDescriptor->attributes()->object(1)->setFormat(
        MTL::VertexFormatFloat3);
    vertexDescriptor->attributes()->object(1)->setOffset(
        pMesh->vertexFormat.normalOffset);
    vertexDescriptor->attributes()->object(1)->setBufferIndex(0);
  }

  // Tangent (float4 at offset 32)
  if (hasTangents) {
    vertexDescriptor->attributes()->object(2)->setFormat(
        MTL::VertexFormatFloat4);
    vertexDescriptor->attributes()->object(2)->setOffset(
        pMesh->vertexFormat.tangentOffset);
    vertexDescriptor->attributes()->object(2)->setBufferIndex(0);
  }

  // TexCoord0 (float2 at offset 48)
  if (hasTexCoords0) {
    vertexDescriptor->attributes()->object(3)->setFormat(
        MTL::VertexFormatFloat2);
    vertexDescriptor->attributes()->object(3)->setOffset(
        pMesh->vertexFormat.texCoord0Offset);
    vertexDescriptor->attributes()->object(3)->setBufferIndex(0);
  }

  // Joints (ushort4 at offset 56) - attribute 6
  if (hasSkinning) {
    vertexDescriptor->attributes()->object(6)->setFormat(
        MTL::VertexFormatUShort4);
    vertexDescriptor->attributes()->object(6)->setOffset(
        pMesh->vertexFormat.jointsOffset);
    vertexDescriptor->attributes()->object(6)->setBufferIndex(0);

    // Weights (float4 at offset 72) - attribute 7
    vertexDescriptor->attributes()->object(7)->setFormat(
        MTL::VertexFormatFloat4);
    vertexDescriptor->attributes()->object(7)->setOffset(
        pMesh->vertexFormat.weightsOffset);
    vertexDescriptor->attributes()->object(7)->setBufferIndex(0);
  }

  // Layout
  vertexDescriptor->layouts()->object(0)->setStride(pMesh->vertexFormat.stride);
  vertexDescriptor->layouts()->object(0)->setStepRate(1);
  vertexDescriptor->layouts()->object(0)->setStepFunction(
      MTL::VertexStepFunctionPerVertex);

  auto renderPipelineDescriptor =
      NS::TransferPtr(MTL4::RenderPipelineDescriptor::alloc()->init());
  renderPipelineDescriptor->setVertexFunctionDescriptor(vertexFunction.get());
  renderPipelineDescriptor->setFragmentFunctionDescriptor(
      fragmentFunction.get());
  renderPipelineDescriptor->setVertexDescriptor(vertexDescriptor.get());
  renderPipelineDescriptor->setRasterSampleCount(_rasterSampleCount);

  renderPipelineDescriptor->colorAttachments()->object(0)->setPixelFormat(
      _colorPixelFormat);

  if (pMaterial->alphaMode == AlphaMode::Blend) {
    renderPipelineDescriptor->colorAttachments()->object(0)->setBlendingState(
        MTL4::BlendStateEnabled);
    renderPipelineDescriptor->colorAttachments()
        ->object(0)
        ->setSourceRGBBlendFactor(MTL::BlendFactorOne);
    renderPipelineDescriptor->colorAttachments()
        ->object(0)
        ->setDestinationRGBBlendFactor(MTL::BlendFactorOneMinusSourceAlpha);
    renderPipelineDescriptor->colorAttachments()
        ->object(0)
        ->setRgbBlendOperation(MTL::BlendOperationAdd);
    renderPipelineDescriptor->colorAttachments()
        ->object(0)
        ->setSourceAlphaBlendFactor(MTL::BlendFactorOne);
    renderPipelineDescriptor->colorAttachments()
        ->object(0)
        ->setDestinationAlphaBlendFactor(MTL::BlendFactorOneMinusSourceAlpha);
    renderPipelineDescriptor->colorAttachments()
        ->object(0)
        ->setAlphaBlendOperation(MTL::BlendOperationAdd);
  }

  NS::Error *pError = nullptr;
  return NS::TransferPtr(_pCompiler->newRenderPipelineState(
      renderPipelineDescriptor.get(), nullptr, &pError));
}

void Metal4Renderer::updateCamera(float deltaTime) {
  InputManager& input = InputManager::shared();

  // Состояние клавиш для разового нажатия
  static bool spaceWasPressed = false;
  static bool leftWasPressed = false;
  static bool rightWasPressed = false;
  
  bool spaceIsPressed = input.isKeyPressed(49);
  bool leftIsPressed = input.isKeyPressed(123);
  bool rightIsPressed = input.isKeyPressed(124);

  if (spaceIsPressed && !spaceWasPressed) {
      _useSceneCamera = !_useSceneCamera;
      std::cout << "Camera Mode: " << (_useSceneCamera ? "SCENE" : "FREE") << std::endl;
  }
  
  if (_useSceneCamera && _pScene) {
      auto cameraView = _pScene->registry.view<CameraComponent>();
      int cameraCount = (int)cameraView.size();
      
      if (cameraCount > 0) {
          if (leftIsPressed && !leftWasPressed) {
              _currentSceneCameraIndex = (_currentSceneCameraIndex - 1 + cameraCount) % cameraCount;
              std::cout << "Switched to Scene Camera Index: " << _currentSceneCameraIndex << std::endl;
          }
          if (rightIsPressed && !rightWasPressed) {
              _currentSceneCameraIndex = (_currentSceneCameraIndex + 1) % cameraCount;
              std::cout << "Switched to Scene Camera Index: " << _currentSceneCameraIndex << std::endl;
          }
      }
  }

  spaceWasPressed = spaceIsPressed;
  leftWasPressed = leftIsPressed;
  rightWasPressed = rightIsPressed;

  // FlyCamera обновляется всегда, чтобы вы могли начать полет в любой момент
  _flyCamera.update(deltaTime, input);
  input.resetMouseDelta();

  if (!_useSceneCamera) {
      matrix_float4x4 viewMatrix = _flyCamera.viewMatrix();
      matrix_float4x4 worldMatrix = simd_inverse(viewMatrix);
      _camera.setTransform(worldMatrix);
  }
}

void Metal4Renderer::updateScene(float deltaTime) {
  if (!_pScene)
    return;

  // Обновляем физику
  _pPhysicsSystem->Update(deltaTime, _pScene->registry);

  // Обновляем новую систему анимации нод
  updateUniversalAnimationSystem(_pScene.get(), deltaTime);

  // Обновляем старую систему скелетной анимации
  updateAnimationSystem(_pScene->registry, deltaTime);

  // Обновляем мировые трансформации через ECS
  if (_pScene->rootEntity != entt::null) {
    updateWorldTransforms(_pScene->registry, _pScene->rootEntity);
  }
}

void Metal4Renderer::drawInMTKView(MTK::View *pView) {
  auto pPool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

  static int frame = 0;
  if (frame++ % 60 == 0) {
  }

  if (!_isTransitioning) {
    auto renderPassDescriptor = pView->currentMTL4RenderPassDescriptor();
    if (renderPassDescriptor) {
      renderLoadingScreen(renderPassDescriptor, pView);
    }
    // Если круг заполнил экран и ресурсы готовы — включаем режим перехода
    if (_hasPreparedResources && _smoothProgress >= 1.0f) {
        // Короткая пауза в 5 кадров
        static int holdFrames = 0;
        if (holdFrames++ > 5) {
            _isTransitioning = true;
            _transitionStartTime = (float)_time;
            std::cout << "[Renderer] Starting Smooth Transition..." << std::endl;
        }
    }
    return;
  }

  if (!_iblReady) {
    if (_pScene && _pScene->pLightingEnvironment &&
        _pScene->pLightingEnvironment->readyEvent) {

      if (_pScene->pLightingEnvironment->readyEvent->signaledValue() >= 1) {
        _iblReady = true;
      } else {
        return;
      }
    } else {
      _iblReady = true;
    }
  }

  auto renderPassDescriptor = pView->currentMTL4RenderPassDescriptor();
  if (!renderPassDescriptor) {

    return;
  }
  
  const auto currentTime = CACurrentMediaTime();
  if (_lastRenderTime == 0)
    _lastRenderTime = currentTime;
  const auto deltaTime = std::min(currentTime - _lastRenderTime, 0.05);
  _lastRenderTime = currentTime;
  _time += deltaTime;

  ImGui_ImplMetal4_NewFrame(renderPassDescriptor);

  ImGuiIO& io = ImGui::GetIO();
  
  // Получаем физический размер (в пикселях) и логический размер (в точках)
  float width = (float)pView->drawableSize().width;
  float height = (float)pView->drawableSize().height;
  float logicalWidth = (float)pView->bounds().size.width;
  
  // Рассчитываем масштаб (обычно 2.0 для Retina, 1.0 для обычных экранов)
  float scale = width / logicalWidth;
  
  io.DisplaySize = ImVec2(logicalWidth, height / scale);
  io.DisplayFramebufferScale = ImVec2(scale, scale);
  io.DeltaTime = (float)deltaTime > 0.0f ? (float)deltaTime : 1.0f/60.0f;

  ImGui::NewFrame();
  drawEngineUI(pView, (float)deltaTime);

  // Reversed-Z: clear depth to 0.0
  renderPassDescriptor->depthAttachment()->setClearDepth(0.0);
  if (_frameIndex >= kMaxFramesInFlight) {
    const auto valueToWait = _frameIndex - kMaxFramesInFlight + 1;
    _pFrameCompletionEvent->waitUntilSignaledValue(valueToWait, 8);
  }

  // 1. Calculate total joints needed this frame
  uint32_t totalNeededJoints = 0;
  if (_pScene) {
    auto animView = _pScene->registry.view<AnimatorComponent, SkeletonComponent, MeshComponent>();
    for (auto [ent, animator, skeleton, mc] : animView.each()) {
      totalNeededJoints += (uint32_t)mc.mesh->jointRemapping.size();
    }
  }

  // 2. Grow buffers if necessary
  if (totalNeededJoints > _skinningConfiguredCapacity) {
    _skinningConfiguredCapacity = std::max(totalNeededJoints, (uint32_t)_skinningConfiguredCapacity * 2);
    size_t newSize = _skinningConfiguredCapacity * sizeof(simd_float4x4);
    
    std::cout << "[Renderer] Growing skinning buffer to capacity: " << _skinningConfiguredCapacity << " (" << newSize / 1024 << " KB)" << std::endl;
    
    _pSkinningBuffers.clear();
    for (int i = 0; i < kMaxFramesInFlight; i++) {
      _pSkinningBuffers.push_back(NS::TransferPtr(_pDevice->newBuffer(newSize, MTL::ResourceStorageModeShared)));
    }
    // Update residency set since buffers changed
    makeSceneResourcesResident(_pScene.get());
  }

  // 3. Upload joint matrices
  uint32_t currentGlobalJointOffset = 0;
  _entityToJointOffset.clear();

  if (_pScene && totalNeededJoints > 0) {
    auto skinBuffer = _pSkinningBuffers[_frameIndex % kMaxFramesInFlight].get();
    simd_float4x4 *gpuMatrices = (simd_float4x4 *)skinBuffer->contents();

    auto animView = _pScene->registry.view<AnimatorComponent, SkeletonComponent, MeshComponent>();
    for (auto [ent, animator, skeleton, mc] : animView.each()) {
      const auto &animatedMatrices = animator.player.getJointMatrices();
      Mesh *mesh = mc.mesh.get();

      if (!mesh->jointRemapping.empty()) {
        uint32_t meshJointCount = (uint32_t)mesh->jointRemapping.size();
        _entityToJointOffset[ent] = currentGlobalJointOffset;

        for (uint32_t i = 0; i < meshJointCount; i++) {
          int ozzIdx = mesh->jointRemapping[i];
          if (ozzIdx != -1) {
            gpuMatrices[currentGlobalJointOffset + i] = simd_mul(
                animatedMatrices[ozzIdx], mesh->inverseBindMatrices[i]);
          } else {
            gpuMatrices[currentGlobalJointOffset + i] = mesh->inverseBindMatrices[i];
          }
        }
        currentGlobalJointOffset += meshJointCount;
      }
    }
    _pVertexArgumentTable->setAddress(skinBuffer->gpuAddress(), vertexBufferSkinning);
  }

  updateScene(deltaTime);
  updateCamera(deltaTime);

  matrix_float4x4 viewMatrix = _camera.viewMatrix();
  float fov = _camera.fieldOfViewDegrees;
  float nearZ = _camera.nearZ;
  float farZ = _camera.farZ;
  simd_float3 cameraPos = _camera.position;

  // Пытаемся найти нужную камеру в ECS
  if (_pScene && _useSceneCamera) {
      auto cameraView = _pScene->registry.view<CameraComponent, WorldTransformComponent>();
      int counter = 0;
      for (auto entity : cameraView) {
          if (counter == _currentSceneCameraIndex) {
              auto &cc = cameraView.get<CameraComponent>(entity);
              auto &wt = cameraView.get<WorldTransformComponent>(entity);
              
              viewMatrix = simd_inverse(wt.world);
              fov = cc.fov;
              nearZ = cc.nearZ;
              farZ = cc.farZ;
              cameraPos = { wt.world.columns[3].x, wt.world.columns[3].y, wt.world.columns[3].z };
              break;
          }
          counter++;
      }
      
      // Если индекс оказался некорректным (камера пропала), сбрасываем его
      if (counter < _currentSceneCameraIndex) {
          _currentSceneCameraIndex = 0;
      }
  }

  const auto frameIdx = _frameIndex % kMaxFramesInFlight;
  auto allocator = _pCommandAllocators[frameIdx].get();
  allocator->reset();

  RingBuffer *constantsBuffer = _pConstantBuffers[frameIdx];
  constantsBuffer->reset();

  _pCommandBuffer->beginCommandBuffer(allocator);

  const auto commandEncoder =
      _pCommandBuffer->renderCommandEncoder(renderPassDescriptor);

  commandEncoder->setFrontFacingWinding(MTL::WindingCounterClockwise);

  commandEncoder->setArgumentTable(_pVertexArgumentTable.get(),
                                   MTL::RenderStageVertex);
  commandEncoder->setArgumentTable(_pFragmentArgumentTable.get(),
                                   MTL::RenderStageFragment);

  auto lightView = constantsBuffer->copy(_pScene->lights);
  _pFragmentArgumentTable->setAddress(lightView.gpuAddress(),
                                      fragmentBufferLights);

  CGSize drawableSize = pView->drawableSize();
  float aspectRatio = (float)(drawableSize.width / drawableSize.height);
  
  // Создаем временную камеру для вычисления проекции (или вычисляем вручную)
  PerspectiveCamera tempCam;
  tempCam.fieldOfViewDegrees = fov;
  tempCam.nearZ = nearZ;
  tempCam.farZ = farZ;
  matrix_float4x4 projectionMatrix = tempCam.projectionMatrix(aspectRatio);

  matrix_float4x4 viewProjectionMatrix =
      matrix_multiply(projectionMatrix, viewMatrix);

  FrameConstants frameConstants;
  frameConstants.viewMatrix = viewMatrix;
  frameConstants.projectionMatrix = projectionMatrix;
  frameConstants.viewProjectionMatrix = viewProjectionMatrix;
  frameConstants.environmentRotation = matrix_identity_float3x3;

  if (_pScene->pLightingEnvironment) {
    frameConstants.environmentIntensity =
        _pScene->pLightingEnvironment->intensity;
    frameConstants.specularEnvironmentMipCount =
        (uint32_t)_pScene->pLightingEnvironment->specularMipLevelCount;
  } else {
    frameConstants.environmentIntensity = 1.0f;
    frameConstants.specularEnvironmentMipCount = 1;
  }

  frameConstants.cameraPosition = cameraPos;
  frameConstants.activeLightCount = (uint32_t)_pScene->lights.size();

  auto frameView = constantsBuffer->copy(frameConstants);

  _pVertexArgumentTable->setAddress(frameView.gpuAddress(),
                                    vertexBufferFrameConstants);
  _pFragmentArgumentTable->setAddress(frameView.gpuAddress(),
                                      fragmentBufferFrameConstants);

  std::vector<DrawCall> drawCalls;
  drawCalls.reserve(100);

  auto meshView =
      _pScene->registry.view<MeshComponent, WorldTransformComponent, NameComponent>();
  
  for (auto [entity, meshComp, worldTransform, nameComp] : meshView.each()) {
    auto &mesh = meshComp.mesh;
    if (!mesh)
      continue;
      simd_float4 localPos = {worldTransform.world.columns[3].x,
                            worldTransform.world.columns[3].y,
                            worldTransform.world.columns[3].z, 1.0f};
    simd_float4 modelViewPos4 = matrix_multiply(viewMatrix, localPos);
    simd_float3 modelViewPos = {modelViewPos4.x, modelViewPos4.y,
                                modelViewPos4.z};

    for (auto &submesh : mesh->submeshes) {
      if (submesh.materialIndex < mesh->materials.size()) {
        Material *pMaterial = &mesh->materials[submesh.materialIndex];

        DrawCall dc;
        dc.mesh = mesh;
        dc.submesh = &submesh;
        dc.material = pMaterial;
        dc.modelTransform = worldTransform.world;
        dc.modelViewPosition = modelViewPos;
        dc.entity = entity;

        drawCalls.push_back(dc);
      }
    }
  }

  std::sort(drawCalls.begin(), drawCalls.end(),
            [](const DrawCall &a, const DrawCall &b) {
              int leftSort = a.material->relativeSortOrder();
              int rightSort = b.material->relativeSortOrder();

              if (leftSort > 0 && rightSort > 0) {
                return a.modelViewPosition.z < b.modelViewPosition.z;
              }
              return leftSort < rightSort;
            });

  if (auto ibl = _pScene->pLightingEnvironment) {
    _pCommandQueue->wait(ibl->readyEvent.get(), 1);

    _pFragmentArgumentTable->setTexture(
        ibl->diffuseCubeTexture.get()->gpuResourceID(),
        fragmentTextureDiffuseEnvironment);
    _pFragmentArgumentTable->setTexture(
        ibl->specularCubeTexture.get()->gpuResourceID(),
        fragmentTextureSpecularEnvironment);
    _pFragmentArgumentTable->setTexture(
        ibl->scaleAndBiasLookupTexture.get()->gpuResourceID(),
        fragmentTextureGGXLookup);
  }

  for (const auto &dc : drawCalls) {
    commandEncoder->pushDebugGroup(
        NS::String::string(dc.mesh->name.c_str(), NS::UTF8StringEncoding));

    if (dc.material->alphaMode == AlphaMode::Opaque) {
      commandEncoder->setDepthStencilState(
          _pDepthStencilStates[(int)AlphaMode::Opaque].get());
    } else if (dc.material->alphaMode == AlphaMode::Mask) {
      commandEncoder->setDepthStencilState(
          _pDepthStencilStates[(int)AlphaMode::Mask].get());
    } else {
      commandEncoder->setDepthStencilState(
          _pDepthStencilStates[(int)AlphaMode::Blend].get());
    }

    for (size_t i = 0; i < dc.mesh->vertexBuffers.size(); ++i) {
      if (vertexBuffer0 + i < VertexBufferCount) {
        _pVertexArgumentTable->setAddress(
            dc.mesh->vertexBuffers[i].pBuffer->gpuAddress(), (uint32_t)(vertexBuffer0 + i));
      }
    }

    // Instance Constants
    InstanceConstants instanceConstants;
    instanceConstants.modelMatrix = dc.modelTransform;

    simd_float3x3 model3x3 = {simd_make_float3(dc.modelTransform.columns[0]),
                              simd_make_float3(dc.modelTransform.columns[1]),
                              simd_make_float3(dc.modelTransform.columns[2])};

    instanceConstants.normalMatrix = simd_transpose(simd_inverse(model3x3));

    // Look up the skinning offset for this entity
    instanceConstants.skinningBufferOffset = 0;
    if (_entityToJointOffset.count(dc.entity)) {
      instanceConstants.skinningBufferOffset = _entityToJointOffset[dc.entity];
    }

    auto instanceView = constantsBuffer->copy(instanceConstants);
    _pVertexArgumentTable->setAddress(instanceView.gpuAddress(),
                                      vertexBufferInstanceConstants);
    _pFragmentArgumentTable->setAddress(instanceView.gpuAddress(),
                                        fragmentBufferInstanceConstants);

    if (dc.material->pRenderPipelineState) {
      commandEncoder->setRenderPipelineState(
          dc.material->pRenderPipelineState.get());
    }

    if (dc.material->bufferView.pBuffer) {
      _pFragmentArgumentTable->setAddress(dc.material->bufferView.gpuAddress(),
                                          fragmentBufferMaterial);
    }

    if (!_pSkinningBuffers.empty()) {
      auto skinBuffer =
          _pSkinningBuffers[_frameIndex % kMaxFramesInFlight].get();
      _pVertexArgumentTable->setAddress(skinBuffer->gpuAddress(),
                                        vertexBufferSkinning);
    }

    commandEncoder->drawIndexedPrimitives(
        dc.submesh->primitiveType, dc.submesh->indexCount,
        dc.submesh->indexType, dc.submesh->indexBuffer.gpuAddress(),
        dc.submesh->indexBuffer.length);

    commandEncoder->popDebugGroup();
  }

  // Рисуем белый оверлей поверх сцены, если идет переход
  drawTransitionOverlay(commandEncoder, pView);

  // Draw ImGui on top of EVERYTHING
  ImGui::Render();
  
  // Передаем ResidencySet внутрь, чтобы бэкенд сам обеспечил видимость всех буферов и новых текстур
  ImGui_ImplMetal4_RenderDrawData(ImGui::GetDrawData(), _pCommandBuffer.get(), commandEncoder, _pResidencySet.get());

  commandEncoder->endEncoding();

  _pCommandBuffer->endCommandBuffer();

  const auto drawable = pView->currentDrawable();

  _pCommandQueue->wait(drawable);
  const MTL4::CommandBuffer *pCmdBufs[] = {_pCommandBuffer.get()};
  _pCommandQueue->commit(pCmdBufs, 1);
  _pCommandQueue->signalDrawable(drawable);
  drawable->present();

  const auto valueToSignal = _frameIndex;
  _pCommandQueue->signalEvent(_pFrameCompletionEvent.get(), valueToSignal);

  _frameIndex++;
}

void Metal4Renderer::drawableSizeWillChange(MTK::View *pView, CGSize size) {
  // resize
}

void Metal4Renderer::configure(MTK::View *pView) {
  pView->setDevice(_pDevice.get());
  pView->setColorPixelFormat(_colorPixelFormat);
  pView->setClearColor(MTL::ClearColor(0.1f, 0.1f, 0.1f, 1.0f));
  pView->setDepthStencilPixelFormat(_depthStencilPixelFormat);
  pView->setSampleCount(_rasterSampleCount);

  pView->setDelegate(this);

  CA::MetalLayer *pLayer = (CA::MetalLayer *)pView->layer();
  _pCommandQueue->addResidencySet(pLayer->residencySet());
  _pCommandQueue->addResidencySet(_pResidencySet.get());
}

void Metal4Renderer::buildJointMapping(Mesh *pMesh,
                                       const ozz::animation::Skeleton *pSkeleton) {
  if (!pMesh || !pSkeleton || pMesh->jointNames.empty())
    return;

  pMesh->jointRemapping.clear();
  pMesh->jointRemapping.resize(pMesh->jointNames.size(), -1);

  int matched = 0;
  for (size_t i = 0; i < pMesh->jointNames.size(); ++i) {
    const std::string &boneName = pMesh->jointNames[i];
    bool found = false;
    for (int j = 0; j < pSkeleton->num_joints(); ++j) {
      if (boneName == pSkeleton->joint_names()[j]) {
        pMesh->jointRemapping[i] = j;
        matched++;
        found = true;
        break;
      }
    }
  }
  std::cout << "[Renderer] Joint Mapping: matched " << matched << " of " << pMesh->jointNames.size() << " joints." << std::endl;
}

void Metal4Renderer::drawTransitionOverlay(MTL4::RenderCommandEncoder *pEncoder, MTK::View *pView) {
    if (!_pLoadingPSO || _transitionAlpha <= 0.0f) return;

    // Рассчитываем прогресс перехода по времени (длительность 0.5 секунды)
    float duration = 0.5f;
    float elapsed = (float)_time - _transitionStartTime;
    float normalizedTime = std::min(elapsed / duration, 1.0f);
    
    // Используем плавную кривую (Cubic Ease-Out), чтобы проявление было мягким в начале
    // 1 - t^3
    _transitionAlpha = 1.0f - (normalizedTime * normalizedTime * normalizedTime);

    if (_transitionAlpha <= 0.001f) {
        _transitionAlpha = 0.0f;
        return;
    }

    pEncoder->setRenderPipelineState(_pLoadingPSO.get());
    pEncoder->setDepthStencilState(_pDepthStencilStates[3].get());
    
    struct LoadingConstants {
        float progress;
        float time;
        simd_float2 resolution;
        float alpha;
    } constants;

    constants.progress = _smoothProgress;
    constants.time = (float)_time;
    constants.resolution = {(float)pView->drawableSize().width, (float)pView->drawableSize().height};
    constants.alpha = _transitionAlpha;

    RingBuffer *constantsBuffer = _pConstantBuffers[_frameIndex % kMaxFramesInFlight];
    auto view = constantsBuffer->copy(constants);

    pEncoder->setArgumentTable(_pFragmentArgumentTable.get(), MTL::RenderStageFragment);
    _pFragmentArgumentTable->setAddress(view.gpuAddress(), 0);

    pEncoder->drawPrimitives(MTL::PrimitiveTypeTriangle, (NS::UInteger)0, (NS::UInteger)3);
}

void Metal4Renderer::renderLoadingScreen(MTL4::RenderPassDescriptor *pDescriptor, MTK::View *pView) {
    const auto frameIdx = _frameIndex % kMaxFramesInFlight;
    auto allocator = _pCommandAllocators[frameIdx].get();
    allocator->reset();

    const auto currentTime = CACurrentMediaTime();
    if (_lastRenderTime == 0) _lastRenderTime = currentTime;
    const auto deltaTime = std::min(currentTime - _lastRenderTime, 0.05);
    _lastRenderTime = currentTime;
    _time += deltaTime;
  ImGui::GetIO().DeltaTime = (float)deltaTime;

    _pCommandBuffer->beginCommandBuffer(allocator);
    const auto commandEncoder = _pCommandBuffer->renderCommandEncoder(pDescriptor);

    if (_pLoadingPSO) {
        commandEncoder->setRenderPipelineState(_pLoadingPSO.get());
        
        float target = _loadingProgress.load();
        // Если ресурсы готовы, цель ВСЕГДА 1.0
        if (_hasPreparedResources) target = 1.0f;

        float speed = _hasPreparedResources ? 0.15f : 0.05f;
        
        float diff = target - _smoothProgress;
        _smoothProgress += diff * speed;

        // Если ресурсы готовы, гарантируем движение вперед
        if (_hasPreparedResources && _smoothProgress < 1.0f) {
            _smoothProgress += 0.01f; 
        }

        // Логируем, если застряли (раз в 60 кадров)
        static int stuckCounter = 0;
        if (stuckCounter++ % 60 == 0) {
            std::cout << "[Loading] Smooth: " << _smoothProgress << " Target: " << target << " Ready: " << (_hasPreparedResources ? "YES" : "NO") << std::endl;
        }

        // Если круг математически закрыл экран (1.0), даем ему еще чуть-чуть запаса для Fade Out
        if (_hasPreparedResources && _smoothProgress >= 1.0f) {
            _smoothProgress = 1.0f;
        }

        struct LoadingConstants {
            float progress;
            float time;
            simd_float2 resolution;
            float alpha;
        } constants;

        constants.progress = _smoothProgress;
        constants.time = (float)_time;
        constants.resolution = {(float)pView->drawableSize().width, (float)pView->drawableSize().height};
        constants.alpha = 1.0f; // В фазе загрузки альфа всегда 1

        RingBuffer *constantsBuffer = _pConstantBuffers[frameIdx];
        auto view = constantsBuffer->copy(constants);

        commandEncoder->setArgumentTable(_pFragmentArgumentTable.get(), MTL::RenderStageFragment);
        _pFragmentArgumentTable->setAddress(view.gpuAddress(), 0);

        commandEncoder->drawPrimitives(MTL::PrimitiveTypeTriangle, (NS::UInteger)0, (NS::UInteger)3);
    }

    commandEncoder->endEncoding();
    _pCommandBuffer->endCommandBuffer();

    const auto drawable = pView->currentDrawable();
    const MTL4::CommandBuffer *pCmdBufs[] = {_pCommandBuffer.get()};
    _pCommandQueue->commit(pCmdBufs, 1);
    _pCommandQueue->signalDrawable(drawable);
    drawable->present();
    _frameIndex++;
}

void Metal4Renderer::drawEngineUI(MTK::View *pView, float deltaTime) {
    ImGui::Begin("Paloma Engine Debug");

    if (ImGui::CollapsingHeader("Performance", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Frame Time: %.3f ms", 1000.0f / ImGui::GetIO().Framerate);
        ImGui::Text("Frame Index: %llu", _frameIndex);
    }

    if (ImGui::CollapsingHeader("Renderer Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Use Scene Camera", &_useSceneCamera);
        ImGui::Text("Sample Count: %d", _rasterSampleCount);
    }

    if (_pScene && ImGui::CollapsingHeader("Scene Hierarchy", ImGuiTreeNodeFlags_DefaultOpen)) {
        static entt::entity selected = entt::null;

        if (ImGui::BeginChild("Hierarchy", ImVec2(0, 200), true)) {
            auto view = _pScene->registry.view<NameComponent>();
            for (auto entity : view) {
                auto &name = view.get<NameComponent>(entity).name;
                bool isSelected = (selected == entity);
                
                // Используем указатель на энтити для гарантированной уникальности ID
                ImGui::PushID((int)entity);
                if (ImGui::Selectable(name.c_str(), isSelected)) {
                    selected = entity;
                }
                ImGui::PopID();
            }
            ImGui::EndChild();
        }

        if (selected != entt::null && _pScene->registry.valid(selected)) {
            ImGui::Separator();
            ImGui::Text("Inspector");
            
            if (auto* nameComp = _pScene->registry.try_get<NameComponent>(selected)) {
                ImGui::Text("Name: %s", nameComp->name.c_str());
            }

            if (auto* transform = _pScene->registry.try_get<TransformComponent>(selected)) {
                float pos[3] = { transform->position.x, transform->position.y, transform->position.z };
                if (ImGui::DragFloat3("Position", pos, 0.1f)) {
                    transform->position = { pos[0], pos[1], pos[2] };
                    transform->isDirty = true;
                }

                float sc[3] = { transform->scale.x, transform->scale.y, transform->scale.z };
                if (ImGui::DragFloat3("Scale", sc, 0.1f)) {
                    transform->scale = { sc[0], sc[1], sc[2] };
                    transform->isDirty = true;
                }
            }

            if (auto* animator = _pScene->registry.try_get<AnimatorComponent>(selected)) {
                ImGui::Separator();
                ImGui::Text("Animation");
                if (animator->pAnimation) {
                    const char* animName = animator->pAnimation->name();
                    ImGui::Text("Current: %s", (animName && animName[0]) ? animName : "Default");
                    ImGui::Text("Time: %.2f / %.2f", animator->player.getCurrentTime(), animator->player.getDuration());
                }
            }
        }
    }

    ImGui::End();
}
