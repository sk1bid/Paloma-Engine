//
//  Application.cpp
//  Paloma Engine
//
//  Created by Gemini CLI on 08.03.2026.
//

#include "Application.hpp"
#include "StateManager.hpp"
#include "imgui.h"

namespace Paloma {

Application::~Application() {
    Shutdown();
}

void Application::Init(MTL::Device* pDevice) {
    _pDevice = NS::RetainPtr(pDevice);
    
    // Создаем рендерер через фабричную функцию
    _pRenderer = static_cast<Metal4Renderer*>(CreateRenderer(_pDevice.get()));
}

void Application::Shutdown() {
    if (_pRenderer) {
        delete _pRenderer;
        _pRenderer = nullptr;
    }
}

} // namespace Paloma
