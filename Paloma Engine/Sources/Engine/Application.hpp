//
//  Application.hpp
//  Paloma Engine
//
//  Created by Gemini CLI on 08.03.2026.
//

#pragma once
#include "Metal/Metal.hpp"
#include "Renderer.hpp"
#include <memory>

namespace Paloma {

/**
 * @brief Главный класс приложения. 
 * Владеет ресурсами Metal и управляет жизненным циклом игры.
 */
class Application {
public:
    static Application& Get() {
        static Application instance;
        return instance;
    }

    /**
     * @brief Инициализация базовых систем Metal и Рендерера.
     */
    void Init(MTL::Device* pDevice);

    /**
     * @brief Завершение работы приложения.
     */
    void Shutdown();

    /**
     * @brief Возвращает текущий рендерер.
     */
    Metal4Renderer* GetRenderer() { return _pRenderer; }

    /**
     * @brief Возвращает графическое устройство.
     */
    MTL::Device* GetDevice() { return _pDevice.get(); }

private:
    Application() = default;
    ~Application();

    NS::SharedPtr<MTL::Device> _pDevice;
    Metal4Renderer* _pRenderer = nullptr;
};

} // namespace Paloma
