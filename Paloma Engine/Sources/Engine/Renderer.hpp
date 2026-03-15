//
//  Renderer.hpp
//  Paloma Engine
//
//  Created by Artem on 20.01.2026.
//

#pragma once
#include "AAPLMathUtilities.h"
#include "BufferUtilites.hpp"
#include "Camera.hpp"
#include "FlyCamera.hpp"
#include "ImageBasedLight.hpp"
#include "Material.hpp"
#include "Mesh.hpp"
#include "Metal/Metal.hpp"
#include "MetalKit/MetalKit.hpp"
#include "OzzLoader.hpp"
#include "OzzPlayer.hpp"
#include "Scene.hpp"
#include "ozz/animation/runtime/animation.h"
#include "ozz/animation/runtime/skeleton.h"
#include "ImGui_ImplMetal4.hpp"
#include "PhysicsSystem.hpp"
#include "DrawList.hpp"
#include <map>
#include <unordered_map>

class RendererInterface : public MTK::ViewDelegate {
public:
  virtual ~RendererInterface() = default;
  virtual void configure(MTK::View *pView) = 0;
  virtual void submit(const Paloma::DrawList& drawList) = 0;
  
  // -- Слой управления памятью для Систем (Middleware) --
  virtual void* lockSkinningBuffer(size_t totalJoints) = 0;
  virtual MTL::GPUAddress getSkinningBufferAddress() const = 0;
  virtual MTL::ResidencySet* getResidencySet() const = 0;
  // TODO: [REMOVED] virtual Scene* getActiveScene() const = 0;
};

RendererInterface *CreateRenderer(MTL::Device *pDevice);

class Metal4Renderer : public RendererInterface {
public:
  Metal4Renderer(MTL::Device *pDevice);
  virtual ~Metal4Renderer() override;

  virtual void drawInMTKView(MTK::View *pView) override;
  virtual void drawableSizeWillChange(MTK::View *pView, CGSize size) override;

  virtual void configure(MTK::View *pView) override;
  virtual void submit(const Paloma::DrawList& drawList) override;

  // -- Реализация управления памятью суставов --
  virtual void* lockSkinningBuffer(size_t totalJoints) override;
  virtual MTL::GPUAddress getSkinningBufferAddress() const override;
  virtual MTL::ResidencySet* getResidencySet() const override { return _pResidencySet.get(); }
  // TODO: [REMOVED] virtual Scene* getActiveScene() const override { return _pActiveScene; }

  // -- Public API for Game States --
  // TODO: [REMOVED] void setScene(Scene* pScene) { _pActiveScene = pScene; }
  
  MTL::Device* getDevice() const { return _pDevice.get(); }
  RingBuffer* getMaterialsBuffer() const { return _pMaterialsBuffer; }
  void setLoadingProgress(float progress) { _loadingProgress = progress; }
  void setResourcesReady(bool ready) { _hasPreparedResources = ready; }
  // TODO: [REMOVED] void setCameraTransform(const matrix_float4x4& transform) { _camera.setTransform(transform); }

private:
  Paloma::DrawList _currentDrawList;
  // TODO: [REMOVED] void updateCamera(float deltaTime);
  // TODO: [REMOVED] void updateScene(float deltaTime);
  void buildJointMapping(Mesh *pMesh, const ozz::animation::Skeleton *pSkeleton);

  void renderLoadingScreen(MTL4::RenderPassDescriptor *pDescriptor, MTK::View *pView);
  void drawTransitionOverlay(MTL4::RenderCommandEncoder *pEncoder, MTK::View *pView);
  void drawEngineUI(MTK::View *pView, float deltaTime);

private:
  NS::SharedPtr<MTL::Device> _pDevice;
  NS::SharedPtr<MTL4::CommandQueue> _pCommandQueue;
  NS::SharedPtr<MTL4::CommandBuffer> _pCommandBuffer;
  std::vector<NS::SharedPtr<MTL4::CommandAllocator>> _pCommandAllocators;

  NS::SharedPtr<MTL::Library> _pLibrary;
  NS::SharedPtr<MTL4::Compiler> _pCompiler;

  NS::SharedPtr<MTL::ResidencySet> _pResidencySet;
  NS::SharedPtr<MTL::SharedEvent> _pFrameCompletionEvent;

  NS::SharedPtr<MTL4::ArgumentTable> _pVertexArgumentTable;
  NS::SharedPtr<MTL4::ArgumentTable> _pFragmentArgumentTable;

  NS::SharedPtr<MTL::RenderPipelineState> _pLoadingPSO;
  std::atomic<float> _loadingProgress{0.0f};
  float _smoothProgress = 0.0f;
  float _transitionAlpha = 1.0f;
  float _transitionStartTime = 0.0f;
  bool _isTransitioning = false;

  MTL::PixelFormat _colorPixelFormat;
  MTL::PixelFormat _depthStencilPixelFormat;
  uint32_t _rasterSampleCount;

  NS::SharedPtr<MTL::DepthStencilState> _pDepthStencilStates[4];

  static constexpr uint64_t kMaxFramesInFlight = 3;
  // TODO: [REMOVED] Scene* _pActiveScene = nullptr;
  // TODO: [REMOVED] PerspectiveCamera _camera;
  // TODO: [REMOVED] FlyCamera _flyCamera;
  RingBuffer *_pConstantBuffers[kMaxFramesInFlight];
  RingBuffer *_pMaterialsBuffer;
  uint64_t _frameIndex = 0;

  // TODO: [REMOVED] bool _useSceneCamera = false;
  // TODO: [REMOVED] int _currentSceneCameraIndex = 0;

  // Animation
  std::vector<NS::SharedPtr<MTL::Buffer>> _pSkinningBuffers;
  size_t _skinningConfiguredCapacity = 0;

  bool _hasPreparedResources = false;
  bool _iblReady = false;
  double _lastRenderTime = 0.0;
  double _time = 0.0;
  std::unique_ptr<Paloma::PhysicsSystem> _pPhysicsSystem;
  
  NS::SharedPtr<MTL::RenderPipelineState> makePipelineState(Mesh *pMesh, Material *pMaterial, bool useIBL);
  std::unordered_map<uint64_t, NS::SharedPtr<MTL::RenderPipelineState>> _psoCache;
};
