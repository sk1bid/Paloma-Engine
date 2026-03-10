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
#include "StateManager.hpp"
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

RendererInterface *CreateRenderer(MTL::Device *pDevice) {
  if (pDevice->supportsFamily(MTL::GPUFamilyMetal4)) {

    return new Metal4Renderer(pDevice);
  } else {

    exit(0);
  }
}

Metal4Renderer::Metal4Renderer(MTL::Device *pDevice)
    : _pDevice(NS::RetainPtr(pDevice)), _pActiveScene(nullptr), _pPhysicsSystem(std::make_unique<Paloma::PhysicsSystem>()) {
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
}

Metal4Renderer::~Metal4Renderer() {
    ImGui_ImplMetal4_Shutdown();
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

  bool useIBL = (_pActiveScene->pLightingEnvironment != nullptr);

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

void Metal4Renderer::drawInMTKView(MTK::View *pView) {
  auto pPool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());

  const auto currentTime = CACurrentMediaTime();
  if (_lastRenderTime == 0.0) _lastRenderTime = currentTime;
  const auto deltaTime = std::min(currentTime - _lastRenderTime, 0.05);
  // Мы не обновляем _lastRenderTime здесь, чтобы логика загрузки и основной отрисовки видела одинаковое время
  
  // -- State Manager Integration --
  Paloma::StateManager::Get().Update((float)deltaTime);

  if (!_isTransitioning) {
    auto renderPassDescriptor = pView->currentMTL4RenderPassDescriptor();
    if (renderPassDescriptor) {
      renderLoadingScreen(renderPassDescriptor, pView);
    }
    if (_hasPreparedResources && _smoothProgress >= 1.0f) {
        static int holdFrames = 0;
        if (holdFrames++ > 5) {
            _isTransitioning = true;
            _transitionStartTime = (float)_time;
        }
    }
    return;
  }

  if (!_iblReady) {
    if (_pActiveScene && _pActiveScene->pLightingEnvironment &&
        _pActiveScene->pLightingEnvironment->readyEvent) {

      if (_pActiveScene->pLightingEnvironment->readyEvent->signaledValue() >= 1) {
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
  
  // -- State UI --
  Paloma::StateManager::Get().DrawUI();

  // Reversed-Z: clear depth to 0.0
  renderPassDescriptor->depthAttachment()->setClearDepth(0.0);
  if (_frameIndex >= kMaxFramesInFlight) {
    const auto valueToWait = _frameIndex - kMaxFramesInFlight + 1;
    _pFrameCompletionEvent->waitUntilSignaledValue(valueToWait, 8);
  }

  // Устанавливаем буфер скиннинга в таблицу аргументов (если он есть)
  if (!_pSkinningBuffers.empty()) {
      auto skinBuffer = _pSkinningBuffers[_frameIndex % kMaxFramesInFlight].get();
      _pVertexArgumentTable->setAddress(skinBuffer->gpuAddress(), vertexBufferSkinning);
  }

  matrix_float4x4 viewMatrix = _camera.viewMatrix();
  float fov = _camera.fieldOfViewDegrees;
  float nearZ = _camera.nearZ;
  float farZ = _camera.farZ;
  simd_float3 cameraPos = _camera.position;

  // Пытаемся найти нужную камеру в ECS
  if (_pActiveScene && _useSceneCamera) {
      auto cameraView = _pActiveScene->registry.view<CameraComponent, WorldTransformComponent>();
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

  auto lightView = constantsBuffer->copy(_pActiveScene->lights);
  _pFragmentArgumentTable->setAddress(lightView.gpuAddress(),
                                      fragmentBufferLights);

  // Расчет проекции с учетом текущего размера вьюпорта (Оригинальная логика)
  CGSize drawableSize = pView->drawableSize();
  float aspectRatio = (float)(drawableSize.width / drawableSize.height);
  matrix_float4x4 projectionMatrix = _camera.projectionMatrix(aspectRatio);
  matrix_float4x4 viewProjectionMatrix = simd_mul(projectionMatrix, viewMatrix);

  FrameConstants frameConstants;
  frameConstants.viewMatrix = viewMatrix;
  frameConstants.projectionMatrix = projectionMatrix;
  frameConstants.viewProjectionMatrix = viewProjectionMatrix;
  frameConstants.environmentRotation = matrix_identity_float3x3;

  if (_pActiveScene->pLightingEnvironment) {
    frameConstants.environmentIntensity =
        _pActiveScene->pLightingEnvironment->intensity;
    frameConstants.specularEnvironmentMipCount =
        (uint32_t)_pActiveScene->pLightingEnvironment->specularMipLevelCount;
  } else {
    frameConstants.environmentIntensity = 1.0f;
    frameConstants.specularEnvironmentMipCount = 1;
  }

  frameConstants.cameraPosition = cameraPos;
  frameConstants.activeLightCount = (uint32_t)_pActiveScene->lights.size();

  auto frameView = constantsBuffer->copy(frameConstants);

  _pVertexArgumentTable->setAddress(frameView.gpuAddress(),
                                    vertexBufferFrameConstants);
  _pFragmentArgumentTable->setAddress(frameView.gpuAddress(),
                                      fragmentBufferFrameConstants);

  // --- Настройка IBL (Окружения) ---
  if (auto ibl = _pActiveScene->pLightingEnvironment) {
      // Ждем завершения генерации IBL на GPU
      _pCommandQueue->wait(ibl->readyEvent.get(), 1);

      _pFragmentArgumentTable->setTexture(
          ibl->diffuseCubeTexture->gpuResourceID(),
          fragmentTextureDiffuseEnvironment);
      _pFragmentArgumentTable->setTexture(
          ibl->specularCubeTexture->gpuResourceID(),
          fragmentTextureSpecularEnvironment);
      _pFragmentArgumentTable->setTexture(
          ibl->scaleAndBiasLookupTexture->gpuResourceID(),
          fragmentTextureGGXLookup);
  }

  // Свет (Lights)
  if (!_currentDrawList.GetLights().empty()) {
      auto lightsView = _pConstantBuffers[_frameIndex % kMaxFramesInFlight]->copy(_currentDrawList.GetLights());
      _pFragmentArgumentTable->setAddress(lightsView.gpuAddress(), fragmentBufferLights);
  }

  // В новой архитектуре мы не собираем DrawCall здесь, а используем _currentDrawList

  // --- RENDERING ---
  const auto& commands = _currentDrawList.GetCommands();
  std::vector<RenderCommand> sortedCommands = commands;

  // 1. Сортировка команд отрисовки (СТРОГО КАК В ОРИГИНАЛЕ)
  std::sort(sortedCommands.begin(), sortedCommands.end(),
            [](const RenderCommand &a, const RenderCommand &b) {
              int leftSort = a.sortOrder;
              int rightSort = b.sortOrder;

              if (leftSort > 0 && rightSort > 0) {
                return a.viewDepth < b.viewDepth;
              }
              return leftSort < rightSort;
            });

  // Применяем таблицы один раз перед циклом (Bindless)
  commandEncoder->setArgumentTable(_pVertexArgumentTable.get(), MTL::RenderStageVertex);
  commandEncoder->setArgumentTable(_pFragmentArgumentTable.get(), MTL::RenderStageFragment);

  // 2. Отрисовка
  for (const auto &cmd : sortedCommands) {
    if (!cmd.pPSO) continue;

    if (cmd.pMesh) {
        commandEncoder->pushDebugGroup(NS::String::string(cmd.pMesh->name.c_str(), NS::UTF8StringEncoding));
    }

    commandEncoder->setRenderPipelineState(cmd.pPSO.get());
    
    // 1. Установка правильного DepthStencilState (Оригинальная логика из бэкапа)
    if (cmd.alphaMode == (uint32_t)AlphaMode::Opaque) {
      commandEncoder->setDepthStencilState(_pDepthStencilStates[(int)AlphaMode::Opaque].get());
    } else if (cmd.alphaMode == (uint32_t)AlphaMode::Mask) {
      commandEncoder->setDepthStencilState(_pDepthStencilStates[(int)AlphaMode::Mask].get());
    } else {
      commandEncoder->setDepthStencilState(_pDepthStencilStates[(int)AlphaMode::Blend].get());
    }

    // 2. Настройка всех вершинных буферов меша (Оригинальная логика)
    if (cmd.pMesh) {
        for (size_t i = 0; i < cmd.pMesh->vertexBuffers.size(); ++i) {
            if (vertexBuffer0 + i < VertexBufferCount) {
                _pVertexArgumentTable->setAddress(cmd.pMesh->vertexBuffers[i].pBuffer->gpuAddress(), (uint32_t)(vertexBuffer0 + i));
            }
        }
    }

    // Instance Constants (Transform)
    InstanceConstants instanceConstants;
    instanceConstants.modelMatrix = cmd.worldMatrix;

    simd_float3x3 model3x3 = {simd_make_float3(cmd.worldMatrix.columns[0]),
                              simd_make_float3(cmd.worldMatrix.columns[1]),
                              simd_make_float3(cmd.worldMatrix.columns[2])};
    instanceConstants.normalMatrix = simd_transpose(simd_inverse(model3x3));
    instanceConstants.skinningBufferOffset = cmd.skinningBufferOffset;

    auto instanceView = constantsBuffer->copy(instanceConstants);
    _pVertexArgumentTable->setAddress(instanceView.gpuAddress(), vertexBufferInstanceConstants);
    _pFragmentArgumentTable->setAddress(instanceView.gpuAddress(), fragmentBufferInstanceConstants);

    // Материал
    _pFragmentArgumentTable->setAddress(cmd.materialBufferAddress, fragmentBufferMaterial);

    // DRAW
    commandEncoder->drawIndexedPrimitives(
        cmd.primitiveType, cmd.indexCount,
        cmd.indexType, cmd.indexBufferAddress,
        cmd.indexOffset);

    if (cmd.pMesh) {
        commandEncoder->popDebugGroup();
    }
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

void Metal4Renderer::submit(const Paloma::DrawList& drawList) {
    _currentDrawList = drawList;
}

void* Metal4Renderer::lockSkinningBuffer(size_t totalNeededJoints) {
    if (totalNeededJoints == 0) return nullptr;

    if (totalNeededJoints > _skinningConfiguredCapacity) {
        _skinningConfiguredCapacity = std::max((size_t)totalNeededJoints, (size_t)_skinningConfiguredCapacity * 2);
        size_t newSize = _skinningConfiguredCapacity * sizeof(simd_float4x4);
        
        _pSkinningBuffers.clear();
        for (int i = 0; i < kMaxFramesInFlight; i++) {
            _pSkinningBuffers.push_back(NS::TransferPtr(_pDevice->newBuffer(newSize, MTL::ResourceStorageModeShared)));
        }
        if (_pActiveScene) makeSceneResourcesResident(_pActiveScene);
    }

    return _pSkinningBuffers[_frameIndex % kMaxFramesInFlight]->contents();
}

MTL::GPUAddress Metal4Renderer::getSkinningBufferAddress() const {
    if (_pSkinningBuffers.empty()) return 0;
    return _pSkinningBuffers[_frameIndex % kMaxFramesInFlight]->gpuAddress();
}

