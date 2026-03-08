//
//  ImGui_ImplMetal4.cpp
//  Paloma Engine (Metal 4 Backend)
//
//  Created by Gemini CLI on 08.03.2026.
//

#include "ImGui_ImplMetal4.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "Metal/Metal.hpp"
#include "Foundation/Foundation.hpp"
#include <simd/simd.h>
#include <vector>
#include <chrono>
#include <mutex>

#ifndef IM_OFFSETOF
#define IM_OFFSETOF(_TYPE,_MEMBER) ((size_t)&(((_TYPE*)0)->_MEMBER))
#endif

struct MetalTexture {
    NS::SharedPtr<MTL::Texture> texture;
    MetalTexture(MTL::Texture* t) : texture(NS::RetainPtr(t)) {}
};

struct MetalBuffer {
    NS::SharedPtr<MTL::Buffer> buffer;
    double lastReuseTime;

    MetalBuffer(MTL::Device* device, size_t length) {
        buffer = NS::TransferPtr(device->newBuffer(length, MTL::ResourceStorageModeShared));
        lastReuseTime = GetTimestamp();
    }

    static double GetTimestamp() {
        auto now = std::chrono::high_resolution_clock::now();
        return std::chrono::duration<double>(now.time_since_epoch()).count();
    }
};

struct ImGui_ImplMetal4_Data {
    MTL::Device* Device;
    NS::SharedPtr<MTL::RenderPipelineState> PipelineState;
    NS::SharedPtr<MTL::DepthStencilState> DepthStencilState;
    
    NS::SharedPtr<MTL4::ArgumentTable> ArgumentTables[3];
    int CurrentFrameIndex;
    
    MTL::PixelFormat CurrentColorFormat;
    MTL::PixelFormat CurrentDepthFormat;
    NS::UInteger CurrentSampleCount;

    std::vector<MetalBuffer*> BufferCache;
    std::vector<MetalBuffer*> UsedBuffers[3];
    std::vector<MTL::Texture*> NewTexturesThisFrame;
    
    std::mutex CacheMutex;
    double LastBufferCachePurge;

    ImGui_ImplMetal4_Data() : Device(nullptr), 
                             CurrentColorFormat(MTL::PixelFormatInvalid),
                             CurrentDepthFormat(MTL::PixelFormatInvalid),
                             CurrentSampleCount(0),
                             CurrentFrameIndex(0),
                             LastBufferCachePurge(0) {}
};

static ImGui_ImplMetal4_Data* ImGui_ImplMetal4_GetBackendData() {
    return ImGui::GetCurrentContext() ? (ImGui_ImplMetal4_Data*)ImGui::GetIO().BackendRendererUserData : nullptr;
}

static MetalBuffer* DequeueReusableBuffer(MTL::Device* device, size_t length) {
    ImGui_ImplMetal4_Data* bd = ImGui_ImplMetal4_GetBackendData();
    if (!bd) return nullptr;
    
    std::lock_guard<std::mutex> lock(bd->CacheMutex);
    double now = MetalBuffer::GetTimestamp();

    if (now - bd->LastBufferCachePurge > 2.0) {
        auto it = bd->BufferCache.begin();
        while (it != bd->BufferCache.end()) {
            if (now - (*it)->lastReuseTime > 3.0) {
                delete *it;
                it = bd->BufferCache.erase(it);
            } else {
                ++it;
            }
        }
        bd->LastBufferCachePurge = now;
    }

    MetalBuffer* best = nullptr;
    for (auto it = bd->BufferCache.begin(); it != bd->BufferCache.end(); ++it) {
        if ((*it)->buffer->length() >= length) {
            if (!best || (*it)->lastReuseTime < best->lastReuseTime) {
                best = *it;
            }
        }
    }

    if (best) {
        for (auto it = bd->BufferCache.begin(); it != bd->BufferCache.end(); ++it) {
            if (*it == best) {
                bd->BufferCache.erase(it);
                break;
            }
        }
        best->lastReuseTime = now;
        bd->UsedBuffers[bd->CurrentFrameIndex % 3].push_back(best);
        return best;
    }

    MetalBuffer* nb = new MetalBuffer(device, length);
    bd->UsedBuffers[bd->CurrentFrameIndex % 3].push_back(nb);
    return nb;
}

void ImGui_ImplMetal4_UpdateTexture(ImTextureData* tex);

bool ImGui_ImplMetal4_Init(MTL::Device* device) {
    if (!device) return false;

    ImGuiIO& io = ImGui::GetIO();
    IMGUI_CHECKVERSION();

    ImGui_ImplMetal4_Data* bd = IM_NEW(ImGui_ImplMetal4_Data)();
    bd->Device = device;
    io.BackendRendererUserData = (void*)bd;
    io.BackendRendererName = "imgui_impl_metal4";
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

    NS::Error* error = nullptr;
    auto argDesc = NS::TransferPtr(MTL4::ArgumentTableDescriptor::alloc()->init());
    argDesc->setMaxBufferBindCount(8);
    argDesc->setMaxTextureBindCount(8);
    
    for (int i = 0; i < 3; i++) {
        bd->ArgumentTables[i] = NS::TransferPtr(device->newArgumentTable(argDesc.get(), &error));
        if (!bd->ArgumentTables[i]) return false;
    }

    return true;
}

void ImGui_ImplMetal4_Shutdown() {
    ImGui_ImplMetal4_Data* bd = ImGui_ImplMetal4_GetBackendData();
    if (!bd) return;
    ImGui_ImplMetal4_InvalidateDeviceObjects();
    for (auto buffer : bd->BufferCache) delete buffer;
    for (int i = 0; i < 3; i++) {
        for (auto buffer : bd->UsedBuffers[i]) delete buffer;
    }
    IM_DELETE(bd);
}

void ImGui_ImplMetal4_NewFrame(MTL4::RenderPassDescriptor* renderPassDescriptor) {
    ImGui_ImplMetal4_Data* bd = ImGui_ImplMetal4_GetBackendData();
    if (!bd) return;

    bd->CurrentFrameIndex++;
    int safeIdx = bd->CurrentFrameIndex % 3;

    std::lock_guard<std::mutex> lock(bd->CacheMutex);
    for (auto b : bd->UsedBuffers[safeIdx]) {
        bd->BufferCache.push_back(b);
    }
    bd->UsedBuffers[safeIdx].clear();
    bd->NewTexturesThisFrame.clear();

    MTL::PixelFormat colorFormat = renderPassDescriptor->colorAttachments()->object(0)->texture()->pixelFormat();
    MTL::PixelFormat depthFormat = MTL::PixelFormatInvalid;
    if (auto depthAttachment = renderPassDescriptor->depthAttachment()) {
        if (depthAttachment->texture()) {
            depthFormat = depthAttachment->texture()->pixelFormat();
        }
    }
    NS::UInteger sampleCount = renderPassDescriptor->colorAttachments()->object(0)->texture()->sampleCount();

    if (!bd->PipelineState || 
        bd->CurrentColorFormat != colorFormat || 
        bd->CurrentDepthFormat != depthFormat || 
        bd->CurrentSampleCount != sampleCount) 
    {
        ImGui_ImplMetal4_CreateDeviceObjects(bd->Device, colorFormat, depthFormat, sampleCount);
    }
}

struct ImGuiUniforms {
    simd_float4x4 projectionMatrix;
};

static void SetupRenderState(ImDrawData* draw_data, MTL4::CommandBuffer* commandBuffer, MTL4::RenderCommandEncoder* commandEncoder, MetalBuffer* vertexBuffer, size_t vertexBufferOffset) {
    ImGui_ImplMetal4_Data* bd = ImGui_ImplMetal4_GetBackendData();
    if (!bd || !bd->PipelineState) return;
    
    auto argTable = bd->ArgumentTables[bd->CurrentFrameIndex % 3].get();

    commandEncoder->setCullMode(MTL::CullModeNone);
    commandEncoder->setDepthStencilState(bd->DepthStencilState.get());

    float L = draw_data->DisplayPos.x;
    float R = draw_data->DisplayPos.x + draw_data->DisplaySize.x;
    float T = draw_data->DisplayPos.y;
    float B = draw_data->DisplayPos.y + draw_data->DisplaySize.y;
    
    simd_float4x4 ortho;
    ortho.columns[0] = { 2.0f / (R - L), 0.0f, 0.0f, 0.0f };
    ortho.columns[1] = { 0.0f, 2.0f / (T - B), 0.0f, 0.0f };
    ortho.columns[2] = { 0.0f, 0.0f, 1.0f, 0.0f };
    ortho.columns[3] = { (R + L) / (L - R), (T + B) / (B - T), 0.0f, 1.0f };

    ImGuiUniforms uniforms;
    uniforms.projectionMatrix = ortho;

    MetalBuffer* uniformBuffer = DequeueReusableBuffer(bd->Device, sizeof(ImGuiUniforms));
    if (uniformBuffer && uniformBuffer->buffer) {
        memcpy(uniformBuffer->buffer->contents(), &uniforms, sizeof(uniforms));
        argTable->setAddress(uniformBuffer->buffer->gpuAddress(), 1);
    }

    MTL::Viewport viewport = {
        0.0, 0.0, 
        (double)(draw_data->DisplaySize.x * draw_data->FramebufferScale.x),
        (double)(draw_data->DisplaySize.y * draw_data->FramebufferScale.y),
        0.0, 1.0
    };
    commandEncoder->setViewport(viewport);

    if (vertexBuffer && vertexBuffer->buffer) {
        argTable->setAddress(vertexBuffer->buffer->gpuAddress() + vertexBufferOffset, 0);
    }
    
    commandEncoder->setRenderPipelineState(bd->PipelineState.get());
    commandEncoder->setArgumentTable(argTable, MTL::RenderStageVertex);
    commandEncoder->setArgumentTable(argTable, MTL::RenderStageFragment);
}

void ImGui_ImplMetal4_RenderDrawData(ImDrawData* draw_data, MTL4::CommandBuffer* commandBuffer, MTL4::RenderCommandEncoder* commandEncoder, MTL::ResidencySet* residencySet) {
    ImGui_ImplMetal4_Data* bd = ImGui_ImplMetal4_GetBackendData();
    if (!bd || !draw_data || draw_data->DisplaySize.x <= 0.0f) return;

    if (draw_data->Textures != nullptr) {
        for (ImTextureData* tex : *draw_data->Textures) {
            if (tex->Status != ImTextureStatus_OK)
                ImGui_ImplMetal4_UpdateTexture(tex);
        }
    }

    size_t vertexBufferLength = (size_t)draw_data->TotalVtxCount * sizeof(ImDrawVert);
    size_t indexBufferLength = (size_t)draw_data->TotalIdxCount * sizeof(ImDrawIdx);
    if (vertexBufferLength == 0 || indexBufferLength == 0) return;

    MetalBuffer* vertexBuffer = DequeueReusableBuffer(bd->Device, vertexBufferLength);
    MetalBuffer* indexBuffer = DequeueReusableBuffer(bd->Device, indexBufferLength);
    if (!vertexBuffer || !indexBuffer) return;

    SetupRenderState(draw_data, commandBuffer, commandEncoder, vertexBuffer, 0);

    if (residencySet) {
        int idx = bd->CurrentFrameIndex % 3;
        for (auto b : bd->UsedBuffers[idx]) 
            residencySet->addAllocation(reinterpret_cast<const MTL::Allocation*>(b->buffer.get()));
        for (auto t : bd->NewTexturesThisFrame)
            residencySet->addAllocation(reinterpret_cast<const MTL::Allocation*>(t));
        ImTextureID fontTexId = ImGui::GetIO().Fonts->TexID.GetTexID();
        if (fontTexId != 0)
            residencySet->addAllocation(reinterpret_cast<const MTL::Allocation*>((uintptr_t)fontTexId));
        residencySet->commit();
    }

    ImVec2 clip_off = draw_data->DisplayPos;
    ImVec2 clip_scale = draw_data->FramebufferScale;
    size_t vtx_buffer_offset = 0;
    size_t idx_buffer_offset = 0;

    auto argTable = bd->ArgumentTables[bd->CurrentFrameIndex % 3].get();

    for (int n = 0; n < draw_data->CmdListsCount; n++) {
        const ImDrawList* draw_list = draw_data->CmdLists[n];
        memcpy((char*)vertexBuffer->buffer->contents() + vtx_buffer_offset, draw_list->VtxBuffer.Data, draw_list->VtxBuffer.Size * sizeof(ImDrawVert));
        memcpy((char*)indexBuffer->buffer->contents() + idx_buffer_offset, draw_list->IdxBuffer.Data, draw_list->IdxBuffer.Size * sizeof(ImDrawIdx));

        for (int cmd_i = 0; cmd_i < draw_list->CmdBuffer.Size; cmd_i++) {
            const ImDrawCmd* pcmd = &draw_list->CmdBuffer[cmd_i];
            if (pcmd->UserCallback) {
                if (pcmd->UserCallback == ImDrawCallback_ResetRenderState)
                    SetupRenderState(draw_data, commandBuffer, commandEncoder, vertexBuffer, vtx_buffer_offset);
                else
                    pcmd->UserCallback(draw_list, pcmd);
            } else {
                ImVec2 clip_min((pcmd->ClipRect.x - clip_off.x) * clip_scale.x, (pcmd->ClipRect.y - clip_off.y) * clip_scale.y);
                ImVec2 clip_max((pcmd->ClipRect.z - clip_off.x) * clip_scale.x, (pcmd->ClipRect.w - clip_off.y) * clip_scale.y);
                if (clip_max.x <= clip_min.x || clip_max.y <= clip_min.y) continue;
                if (pcmd->ElemCount == 0) continue;

                MTL::ScissorRect scissorRect = { 
                    (NS::UInteger)std::max(0.0f, clip_min.x), (NS::UInteger)std::max(0.0f, clip_min.y), 
                    (NS::UInteger)(clip_max.x - clip_min.x), (NS::UInteger)(clip_max.y - clip_min.y) 
                };
                commandEncoder->setScissorRect(scissorRect);

                if (ImTextureID tex_id = pcmd->GetTexID()) {
                    MTL::Texture* tex = (MTL::Texture*)(uintptr_t)tex_id;
                    argTable->setTexture(tex->gpuResourceID(), 0);
                }

                MTL::GPUAddress currentVtxAddress = vertexBuffer->buffer->gpuAddress() + vtx_buffer_offset + (pcmd->VtxOffset * sizeof(ImDrawVert));
                argTable->setAddress(currentVtxAddress, 0);
                
                MTL::GPUAddress currentIndexAddress = indexBuffer->buffer->gpuAddress() + idx_buffer_offset + (pcmd->IdxOffset * sizeof(ImDrawIdx));
                commandEncoder->drawIndexedPrimitives(MTL::PrimitiveTypeTriangle, (NS::UInteger)pcmd->ElemCount, 
                                                     sizeof(ImDrawIdx) == 2 ? MTL::IndexTypeUInt16 : MTL::IndexTypeUInt32,
                                                     currentIndexAddress, (NS::UInteger)0);
            }
        }
        vtx_buffer_offset += draw_list->VtxBuffer.Size * sizeof(ImDrawVert);
        idx_buffer_offset += draw_list->IdxBuffer.Size * sizeof(ImDrawIdx);
    }
}

static void ImGui_ImplMetal4_DestroyTexture(ImTextureData* tex) {
    if (MetalTexture* backend_tex = (MetalTexture*)tex->BackendUserData) {
        delete backend_tex;
        tex->SetTexID(0);
        tex->BackendUserData = nullptr;
    }
    tex->SetStatus(ImTextureStatus_Destroyed);
}

void ImGui_ImplMetal4_UpdateTexture(ImTextureData* tex) {
    ImGui_ImplMetal4_Data* bd = ImGui_ImplMetal4_GetBackendData();
    if (!bd) return;

    if (tex->Status == ImTextureStatus_WantCreate) {
        MTL::TextureDescriptor* textureDescriptor = MTL::TextureDescriptor::texture2DDescriptor(MTL::PixelFormatRGBA8Unorm, (NS::UInteger)tex->Width, (NS::UInteger)tex->Height, false);
        textureDescriptor->setUsage(MTL::TextureUsageShaderRead);
        textureDescriptor->setStorageMode(MTL::StorageModeShared);

        MTL::Texture* texture = bd->Device->newTexture(textureDescriptor);
        texture->replaceRegion(MTL::Region::Make2D(0, 0, (NS::UInteger)tex->Width, (NS::UInteger)tex->Height), 0, tex->Pixels, (NS::UInteger)tex->Width * 4);
        
        MetalTexture* backend_tex = new MetalTexture(texture);
        bd->NewTexturesThisFrame.push_back(texture);
        texture->release();

        tex->SetTexID((ImTextureID)(uintptr_t)backend_tex->texture.get());
        tex->SetStatus(ImTextureStatus_OK);
        tex->BackendUserData = (void*)backend_tex;
    } 
    else if (tex->Status == ImTextureStatus_WantUpdates) {
        MetalTexture* backend_tex = (MetalTexture*)tex->BackendUserData;
        for (ImTextureRect& r : tex->Updates) {
            backend_tex->texture->replaceRegion(MTL::Region::Make2D((NS::UInteger)r.x, (NS::UInteger)r.y, (NS::UInteger)r.w, (NS::UInteger)r.h),
                                                0, tex->GetPixelsAt(r.x, r.y), (NS::UInteger)tex->Width * 4);
        }
        tex->SetStatus(ImTextureStatus_OK);
    } 
    else if (tex->Status == ImTextureStatus_WantDestroy && tex->UnusedFrames > 0) {
        ImGui_ImplMetal4_DestroyTexture(tex);
    }
}

bool ImGui_ImplMetal4_CreateDeviceObjects(MTL::Device* device, 
                                          MTL::PixelFormat colorFormat, 
                                          MTL::PixelFormat depthFormat, 
                                          NS::UInteger sampleCount) {
    ImGui_ImplMetal4_Data* bd = ImGui_ImplMetal4_GetBackendData();
    if (!bd || !device) return false;

    bd->CurrentColorFormat = colorFormat;
    bd->CurrentDepthFormat = depthFormat;
    bd->CurrentSampleCount = sampleCount;

    MTL::DepthStencilDescriptor* dsDesc = MTL::DepthStencilDescriptor::alloc()->init();
    dsDesc->setDepthWriteEnabled(false);
    dsDesc->setDepthCompareFunction(MTL::CompareFunctionAlways);
    bd->DepthStencilState = NS::TransferPtr(device->newDepthStencilState(dsDesc));
    dsDesc->release();

    MTL::Library* library = device->newDefaultLibrary(); 
    if (!library) return false;

    MTL::Function* vertexFunc = library->newFunction(NS::String::string("imgui_vertex_main", NS::UTF8StringEncoding));
    MTL::Function* fragmentFunc = library->newFunction(NS::String::string("imgui_fragment_main", NS::UTF8StringEncoding));

    if (!vertexFunc || !fragmentFunc) {
        if (vertexFunc) vertexFunc->release();
        if (fragmentFunc) fragmentFunc->release();
        library->release();
        return false;
    }

    MTL::VertexDescriptor* vertexDesc = MTL::VertexDescriptor::alloc()->init();
    vertexDesc->attributes()->object(0)->setFormat(MTL::VertexFormatFloat2);
    vertexDesc->attributes()->object(0)->setOffset(offsetof(ImDrawVert, pos));
    vertexDesc->attributes()->object(0)->setBufferIndex(0);
    vertexDesc->attributes()->object(1)->setFormat(MTL::VertexFormatFloat2);
    vertexDesc->attributes()->object(1)->setOffset(offsetof(ImDrawVert, uv));
    vertexDesc->attributes()->object(1)->setBufferIndex(0);
    vertexDesc->attributes()->object(2)->setFormat(MTL::VertexFormatUChar4);
    vertexDesc->attributes()->object(2)->setOffset(offsetof(ImDrawVert, col));
    vertexDesc->attributes()->object(2)->setBufferIndex(0);
    vertexDesc->layouts()->object(0)->setStride(sizeof(ImDrawVert));
    vertexDesc->layouts()->object(0)->setStepFunction(MTL::VertexStepFunctionPerVertex);

    MTL::RenderPipelineDescriptor* psoDesc = MTL::RenderPipelineDescriptor::alloc()->init();
    psoDesc->setVertexFunction(vertexFunc);
    psoDesc->setFragmentFunction(fragmentFunc);
    psoDesc->setVertexDescriptor(vertexDesc);
    psoDesc->setRasterSampleCount(sampleCount);
    psoDesc->setDepthAttachmentPixelFormat(depthFormat);
    
    auto colorAttachment = psoDesc->colorAttachments()->object(0);
    colorAttachment->setPixelFormat(colorFormat); 
    colorAttachment->setBlendingEnabled(true);
    colorAttachment->setRgbBlendOperation(MTL::BlendOperationAdd);
    colorAttachment->setSourceRGBBlendFactor(MTL::BlendFactorSourceAlpha);
    colorAttachment->setDestinationRGBBlendFactor(MTL::BlendFactorOneMinusSourceAlpha);
    colorAttachment->setAlphaBlendOperation(MTL::BlendOperationAdd);
    colorAttachment->setSourceAlphaBlendFactor(MTL::BlendFactorOne);
    colorAttachment->setDestinationAlphaBlendFactor(MTL::BlendFactorOneMinusSourceAlpha);

    NS::Error* error = nullptr;
    bd->PipelineState = NS::TransferPtr(device->newRenderPipelineState(psoDesc, &error));
    
    psoDesc->release();
    vertexDesc->release();
    vertexFunc->release();
    fragmentFunc->release();
    library->release();

    return (bool)bd->PipelineState;
}

void ImGui_ImplMetal4_InvalidateDeviceObjects() {
    ImGui_ImplMetal4_Data* bd = ImGui_ImplMetal4_GetBackendData();
    if (!bd) return;
    bd->PipelineState.reset();
    bd->DepthStencilState.reset();
    
    for (ImTextureData* tex : ImGui::GetPlatformIO().Textures) {
        if (tex->RefCount == 1)
            ImGui_ImplMetal4_DestroyTexture(tex);
    }
}

MTL::Texture* ImGui_ImplMetal4_GetFontTexture() {
    ImTextureID id = ImGui::GetIO().Fonts->TexID.GetTexID();
    if (id == 0) return nullptr;
    return (MTL::Texture*)(uintptr_t)id;
}
