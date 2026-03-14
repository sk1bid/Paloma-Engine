//
//  DrawList.hpp
//  Paloma Engine
//
//  Created by Gemini CLI on 10.03.2026.
//

#pragma once
#include <vector>
#include "ShaderStructures.h"

namespace Paloma {

/**
 * @brief DrawList — это контейнер команд отрисовки для одного кадра.
 * Системы движка (ECS) заполняют его, а Рендерер исполняет.
 */
class DrawList {
public:
    void Clear() {
        commands.clear();
        lights.clear();
    }

    void AddCommand(const RenderCommand& cmd) {
        commands.push_back(cmd);
    }

    void AddLight(const Light& light) {
        lights.push_back(light);
    }

    const std::vector<RenderCommand>& GetCommands() const { return commands; }
    const std::vector<Light>& GetLights() const { return lights; }

private:
    std::vector<RenderCommand> commands;
    std::vector<Light> lights;
};

} // namespace Paloma
