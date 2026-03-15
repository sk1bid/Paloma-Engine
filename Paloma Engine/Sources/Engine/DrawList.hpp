//
//  DrawList.hpp
//  Paloma Engine
//
//  Created by Gemini CLI on 10.03.2026.
//

#pragma once
#include <vector>
#include <simd/simd.h>
#include <Metal/Metal.hpp>
#include "ShaderStructures.h"

namespace Paloma {

struct CameraData {
    simd_float4x4 viewMatrix = matrix_identity_float4x4;
    simd_float3 position = {0, 0, 0};
    float fov = 45.0f;
    float nearZ = 0.1f;
    float farZ = 1000.0f;
};

struct EnvironmentData {
    bool isValid = false;
    MTL::ResourceID diffuseTexture{0};
    MTL::ResourceID specularTexture{0};
    MTL::ResourceID lookupTexture{0};
    float intensity = 1.0f;
    uint32_t specularMipLevelCount = 1;
    MTL::SharedEvent* readyEvent = nullptr;
};

/**
 * @brief DrawList — это контейнер команд отрисовки для одного кадра.
 * Системы движка (ECS) заполняют его, а Рендерер исполняет.
 */
class DrawList {
public:
    void Clear() {
        commands.clear();
        lights.clear();
        envData.isValid = false;
    }

    void AddCommand(const RenderCommand& cmd) {
        commands.push_back(cmd);
    }

    void AddLight(const Light& light) {
        lights.push_back(light);
    }

    void SetCameraData(const CameraData& data) { cameraData = data; }
    void SetEnvironmentData(const EnvironmentData& data) { envData = data; }

    const std::vector<RenderCommand>& GetCommands() const { return commands; }
    const std::vector<Light>& GetLights() const { return lights; }
    const CameraData& GetCameraData() const { return cameraData; }
    const EnvironmentData& GetEnvironmentData() const { return envData; }

private:
    std::vector<RenderCommand> commands;
    std::vector<Light> lights;
    CameraData cameraData;
    EnvironmentData envData;
};

} // namespace Paloma
