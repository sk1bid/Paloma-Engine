//
//  Application.cpp
//  Paloma Engine
//
//  Created by Gemini CLI on 08.03.2026.
//

#include "Application.hpp"
#include "StateManager.hpp"
#include "ResourceManager.hpp"
#include "imgui.h"

namespace Paloma {

Application::~Application() {
    // Деструктор не должен вызывать Shutdown во время завершения программы (static de-initialization),
    // так как порядок удаления синглтонов не гарантирован.
}

void Application::Init(MTL::Device* pDevice) {
    _pDevice = NS::RetainPtr(pDevice);
    
    // Создаем рендерер через фабричную функцию
    _pRenderer = static_cast<Metal4Renderer*>(CreateRenderer(_pDevice.get()));

    // Инициализируем менеджер ресурсов, передавая ResidencySet из рендерера
    ResourceManager::Get().Init(_pDevice.get(), _pRenderer->getResidencySet());
}

void Application::Shutdown() {
    if (_pRenderer) {
        delete _pRenderer;
        _pRenderer = nullptr;
    }
    
    // ResourceManager::Shutdown() не вызываем явно, 
    // он сам очистится при завершении программы.
}

} // namespace Paloma
