//
//  Game.cpp
//  Paloma Engine
//

#include "Game.hpp"

#define NS_PRIVATE_IMPLEMENTATION
#define APPKIT_PRIVATE_IMPLEMENTATION
#define MTL_PRIVATE_IMPLEMENTATION
#define MTK_PRIVATE_IMPLEMENTATION
#define MTLFX_PRIVATE_IMPLEMENTATION
#define MDL_PRIVATE_IMPLEMENTATION
#define CA_PRIVATE_IMPLEMENTATION

#include "AppKit/AppKit.hpp"
#include "Foundation/Foundation.hpp"
#include "Metal/Metal.hpp"
#include "MetalFX/MetalFX.hpp"
#include "MetalKit/MetalKit.hpp"
#include "QuartzCore/QuartzCore.hpp"

#include "Application.hpp"
#include "StateManager.hpp"
#include "GameState.hpp"
#include "imgui.h"

extern "C" void setupInputHandlers();

namespace Paloma {

// Внутренняя обертка: превращаем пользовательский класс Game в IGameState для движка
class GameWrapperState : public IGameState {
public:
    GameWrapperState(Game* game) : _game(game) {}
    virtual ~GameWrapperState() { delete _game; }

    virtual void OnEnter() override { _game->OnStart(); }
    virtual void OnUpdate(float deltaTime) override { _game->OnUpdate(deltaTime); }
    virtual void OnDrawUI() override { _game->OnDrawUI(); }
    virtual void OnResize(float width, float height) override { _game->OnResize(width, height); }
    virtual void OnExit() override {}
private:
    Game* _game;
};

// Внутренний делегат приложения macOS
class EngineAppDelegate : public NS::ApplicationDelegate {
public:
    EngineAppDelegate(Game* game, const std::string& title, int width, int height) 
        : _game(game), _title(title), _width(width), _height(height) {}

    virtual ~EngineAppDelegate() override { 
        ImGui::DestroyContext();
        Application::Get().Shutdown();
    }
    
    virtual void applicationDidFinishLaunching(NS::Notification *pNotification) override {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::StyleColorsDark();

        CGRect frame = {{100, 100}, {(CGFloat)_width, (CGFloat)_height}};
        
        auto pDevice = NS::TransferPtr(MTL::CreateSystemDefaultDevice());
        
        _pWindow = NS::TransferPtr(NS::Window::alloc()->init(
            frame,
            NS::WindowStyleMaskTitled | NS::WindowStyleMaskClosable | NS::WindowStyleMaskResizable,
            NS::BackingStoreBuffered, false));
        
        // Инициализируем приложение
        Application::Get().Init(pDevice.get());
        auto* pRenderer = Application::Get().GetRenderer();
        
        auto pMtkView = MTK::View::alloc()->init(frame, pDevice.get());
        pMtkView->setDelegate(pRenderer);
        
        pRenderer->configure(pMtkView);
        
        _pWindow->setContentView(pMtkView);
        _pWindow->setTitle(NS::String::string(_title.c_str(), NS::UTF8StringEncoding));
        _pWindow->makeKeyAndOrderFront(nullptr);
        
        // Запускаем игру пользователя через обертку
        StateManager::Get().SwitchState(std::make_unique<GameWrapperState>(_game));
        
        setupInputHandlers();
        pMtkView->release();
    }
    
    virtual bool applicationShouldTerminateAfterLastWindowClosed(NS::Application *pSender) override {
        return true;
    }
    
private:
    Game* _game;
    std::string _title;
    int _width;
    int _height;
    NS::SharedPtr<NS::Window> _pWindow;
};

int Game::Run(Game* game, const std::string& title, int width, int height) {
    auto pPool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
    
    EngineAppDelegate delegate(game, title, width, height);
    auto pApp = NS::Application::sharedApplication();
    pApp->setDelegate(&delegate);
    pApp->run();
    
    return 0;
}

} // namespace Paloma
