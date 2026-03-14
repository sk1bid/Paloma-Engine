//
//  ImGui_ImplMetal4.hpp
//  Paloma Engine
//
//  Created by Gemini CLI on 08.03.2026.
//

#ifndef ImGui_ImplMetal4_hpp
#define ImGui_ImplMetal4_hpp

#include "imgui.h"
#include <Metal/Metal.hpp>
#include <vector>

// Forward declarations
namespace MTL4 { class RenderPassDescriptor; class CommandBuffer; class RenderCommandEncoder; class ArgumentTable; }
namespace MTL { class ResidencySet; }

bool ImGui_ImplMetal4_Init(MTL::Device* device);
void ImGui_ImplMetal4_Shutdown();
void ImGui_ImplMetal4_NewFrame(MTL4::RenderPassDescriptor* renderPassDescriptor);

// Теперь принимаем ResidencySet для исключения мерцания
void ImGui_ImplMetal4_RenderDrawData(ImDrawData* draw_data, 
                                    MTL4::CommandBuffer* commandBuffer, 
                                    MTL4::RenderCommandEncoder* commandEncoder,
                                    MTL::ResidencySet* residencySet);

// Ресурсы
bool ImGui_ImplMetal4_CreateDeviceObjects(MTL::Device* device, 
                                          MTL::PixelFormat colorFormat, 
                                          MTL::PixelFormat depthFormat, 
                                          NS::UInteger sampleCount);
void ImGui_ImplMetal4_InvalidateDeviceObjects();

MTL::Texture* ImGui_ImplMetal4_GetFontTexture();

#endif /* ImGui_ImplMetal4_hpp */
