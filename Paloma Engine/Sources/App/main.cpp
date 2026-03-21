//
//  main.cpp
//  Paloma Engine
//
//  Created by Artem on 19.01.2026.
//

#include <cassert>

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

#include "Renderer.hpp"
#include "Application.hpp"
#include "StateManager.hpp"
#include "SandboxState.hpp"
#include "VCState.hpp"
#include "AirHockeyState.hpp"
#include "imgui.h"

extern "C" void setupInputHandlers();

class MyAppDelegate : public NS::ApplicationDelegate {
public:
    virtual ~MyAppDelegate() override { 
        ImGui::DestroyContext();
        Paloma::Application::Get().Shutdown();
    }
    
    virtual void
    applicationDidFinishLaunching(NS::Notification *pNotification) override {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::StyleColorsDark();

        CGRect frame = {{100, 100}, {1024, 768}};
        
        auto pDevice = NS::TransferPtr(MTL::CreateSystemDefaultDevice());
        
        _pWindow = NS::TransferPtr(NS::Window::alloc()->init(
                                                             frame,
                                                             NS::WindowStyleMaskTitled | NS::WindowStyleMaskClosable |
                                                             NS::WindowStyleMaskResizable,
                                                             NS::BackingStoreBuffered, false));
        
        // Инициализируем приложение
        Paloma::Application::Get().Init(pDevice.get());
        auto* pRenderer = Paloma::Application::Get().GetRenderer();
        
        auto pMtkView = MTK::View::alloc()->init(frame, pDevice.get());
        pMtkView->setDelegate(pRenderer);
        
        pRenderer->configure(pMtkView);
        
        _pWindow->setContentView(pMtkView);
        _pWindow->setTitle(NS::String::string("Paloma Engine - Sandbox", NS::UTF8StringEncoding));
        _pWindow->makeKeyAndOrderFront(nullptr);
        
        // Устанавливаем AirHockeyState для теста
        Paloma::StateManager::Get().SwitchState(std::make_unique<Paloma::AirHockeyState>());
        
        setupInputHandlers();
        pMtkView->release();
    }
    
    virtual bool applicationShouldTerminateAfterLastWindowClosed(
                                                                 NS::Application *pSender) override {
                                                                     return true;
                                                                 }
    
private:
    NS::SharedPtr<NS::Window> _pWindow;
};

int main(int argc, char *argv[]) {
    auto pPool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
    
    MyAppDelegate delegate;
    auto pApp = NS::Application::sharedApplication();
    pApp->setDelegate(&delegate);
    pApp->run();
    
    return 0;
}
