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
#include "ozz/animation/runtime/animation.h"
#include "ozz/animation/runtime/skeleton.h"
#include "ImGui_ImplMetal4.hpp"
#include "PhysicsSystem.hpp"
#include "DrawList.hpp"
#include <map>
#include <unordered_map>

namespace Paloma {

/**
 * @brief Ключ для кэширования Render Pipeline State.
 * Содержит все параметры, влияющие на компиляцию шейдера.
 */
struct PipelineStateKey {
    // Vertex Layout
    uint32_t stride = 0;
    bool hasNormals = false;
    bool hasTangents = false;
    bool hasTexCoords0 = false;
    bool hasTexCoords1 = false;
    bool hasColors = false;
    bool hasSkinning = false;

    // Material Properties
    bool hasBaseColorMap = false;
    bool hasNormalMap = false;
    bool hasRoughnessMap = false;
    bool hasMetalnessMap = false;
    bool hasEmissiveMap = false;
    bool hasOcclusionMap = false;
    bool hasOpacityMap = false;
    
    uint8_t baseColorUV = 0;
    uint8_t normalUV = 0;
    uint8_t roughnessUV = 0;
    uint8_t metalnessUV = 0;
    uint8_t emissiveUV = 0;
    uint8_t occlusionUV = 0;
    uint8_t opacityUV = 0;

    uint32_t alphaMode = 0;
    bool useIBL = false;

    bool operator==(const PipelineStateKey& other) const {
        return stride == other.stride &&
               hasNormals == other.hasNormals &&
               hasTangents == other.hasTangents &&
               hasTexCoords0 == other.hasTexCoords0 &&
               hasTexCoords1 == other.hasTexCoords1 &&
               hasColors == other.hasColors &&
               hasSkinning == other.hasSkinning &&
               hasBaseColorMap == other.hasBaseColorMap &&
               hasNormalMap == other.hasNormalMap &&
               hasRoughnessMap == other.hasRoughnessMap &&
               hasMetalnessMap == other.hasMetalnessMap &&
               hasEmissiveMap == other.hasEmissiveMap &&
               hasOcclusionMap == other.hasOcclusionMap &&
               hasOpacityMap == other.hasOpacityMap &&
               baseColorUV == other.baseColorUV &&
               normalUV == other.normalUV &&
               roughnessUV == other.roughnessUV &&
               metalnessUV == other.metalnessUV &&
               emissiveUV == other.emissiveUV &&
               occlusionUV == other.occlusionUV &&
               opacityUV == other.opacityUV &&
               alphaMode == other.alphaMode &&
               useIBL == other.useIBL;
    }
};

} // namespace Paloma

// Специализация std::hash для PipelineStateKey
namespace std {
    template <>
    struct hash<Paloma::PipelineStateKey> {
        size_t operator()(const Paloma::PipelineStateKey& k) const {
            size_t h = 0;
            auto hash_combine = [&](auto val) {
                h ^= std::hash<decltype(val)>{}(val) + 0x9e3779b9 + (h << 6) + (h >> 2);
            };
            hash_combine(k.stride);
            hash_combine(k.hasNormals);
            hash_combine(k.hasTangents);
            hash_combine(k.hasTexCoords0);
            hash_combine(k.hasTexCoords1);
            hash_combine(k.hasColors);
            hash_combine(k.hasSkinning);
            hash_combine(k.hasBaseColorMap);
            hash_combine(k.hasNormalMap);
            hash_combine(k.hasRoughnessMap);
            hash_combine(k.hasMetalnessMap);
            hash_combine(k.hasEmissiveMap);
            hash_combine(k.hasOcclusionMap);
            hash_combine(k.hasOpacityMap);
            hash_combine(k.alphaMode);
            hash_combine(k.useIBL);
            return h;
        }
    };
}

class RendererInterface : public MTK::ViewDelegate {
public:
  virtual ~RendererInterface() = default;
  virtual void configure(MTK::View *pView) = 0;
  virtual void submit(const Paloma::DrawList& drawList) = 0;
  
  // -- Слой управления памятью для Систем (Middleware) --
  virtual void* lockSkinningBuffer(size_t totalJoints) = 0;
  virtual MTL::GPUAddress getSkinningBufferAddress() const = 0;
  virtual MTL::ResidencySet* getResidencySet() const = 0;
  virtual CGSize getDrawableSize() const = 0;
  virtual CGSize getLogicalSize() const = 0;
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
  virtual CGSize getDrawableSize() const override { return _drawableSize; }
  virtual CGSize getLogicalSize() const override { return _logicalSize; }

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
  NS::SharedPtr<MTL::RenderPipelineState> _pDebugPSO;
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
  CGSize _drawableSize = {0, 0};
  CGSize _logicalSize = {0, 0};
  std::unique_ptr<Paloma::PhysicsSystem> _pPhysicsSystem;
  
  NS::SharedPtr<MTL::RenderPipelineState> makePipelineState(Mesh *pMesh, Material *pMaterial, bool useIBL, bool hasSkinning);
  std::unordered_map<Paloma::PipelineStateKey, NS::SharedPtr<MTL::RenderPipelineState>> _psoCache;
};
