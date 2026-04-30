//
//  AirHockeyApp.hpp
//  Paloma Engine
//

#pragma once
#include "Paloma.hpp"
#include "Application.hpp"
#include "VsBotGame.hpp"
#include "NetworkGame.hpp"
#include "NetworkManager.hpp"
#include "imgui.h"

namespace AirHockey {

enum class AppState {
    MainMenu,
    Playing,
    Network,
    InNetworkGame
};

class AirHockeyApp : public Paloma::Game {
    AppState currentState = AppState::MainMenu;
    Paloma::IGameState* gameInstance = nullptr; // Используем базовый интерфейс
    
    char _login[32] = "";
    char _pass[32] = "";
    char _serverIP[128] = "sk1bid.ru";

public:
    ~AirHockeyApp() {
        if (gameInstance) delete gameInstance;
    }

    void OnStart() override {
        // Сразу запускаем игру в режиме наблюдателя (Bot vs Bot)
        gameInstance = new Paloma::VsBotGame(true); 
        gameInstance->OnEnter();
    }

    void StartPlaying() {
        if (gameInstance) {
            // Передаем управление игроку (только для игры против бота)
            if (auto* botGame = dynamic_cast<Paloma::VsBotGame*>(gameInstance)) {
                botGame->SetBotVsBot(false);
                botGame->ResetMatch();
            }
            currentState = AppState::Playing;
        }
    }

    void StopPlaying() {
        if (gameInstance) {
            // Возвращаем управление боту
            if (auto* botGame = dynamic_cast<Paloma::VsBotGame*>(gameInstance)) {
                botGame->SetBotVsBot(true);
                botGame->ResetMatch();
            }
        }
        Paloma::Input::SetMouseCaptured(false);
        currentState = AppState::MainMenu;
    }

    void OnUpdate(float deltaTime) override {
        // Обновляем сетевой менеджер
        Paloma::NetworkManager::Get().Update();

        // Авто-переход в сетевую игру
        if (currentState == AppState::Network && Paloma::NetworkManager::Get().GetState() == Paloma::NetworkState::InMatch) {
            std::cout << "[App] Transitioning to NetworkGame. Clearing world..." << std::endl;
            if (gameInstance) { gameInstance->OnExit(); delete gameInstance; }
            
            Paloma::World::Get().Clear(); // ПОЛНАЯ ОЧИСТКА МИРА
            
            gameInstance = new Paloma::NetworkGame();
            gameInstance->OnEnter();
            currentState = AppState::InNetworkGame;
        }

        if (gameInstance) {
            gameInstance->OnUpdate(deltaTime);
        }
    }

    void OnDrawUI() override {
        if (currentState == AppState::MainMenu) {
            // Рисуем UI игры без счета, чтобы видеть только красивый фон
            if (gameInstance) {
                gameInstance->SetUIVisible(false);
            }
            DrawMainMenu();
        } 
        else if (currentState == AppState::Network) {
            DrawNetworkMenu();
        } 
        else if (currentState == AppState::Playing) {
            if (gameInstance) {
                gameInstance->SetUIVisible(true);
                gameInstance->OnDrawUI();
            }
            
            // Кнопка "Назад в меню"
            ImGui::SetNextWindowPos({(float)Paloma::Application::Get().GetRenderer()->getLogicalSize().width - 150, 10}, ImGuiCond_Always);
            ImGui::Begin("System", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBackground);
            if (ImGui::Button("Quit to Menu", {130, 40})) {
                Paloma::NetworkManager::Get().Shutdown();
                StopPlaying();
            }
            ImGui::End();
        }
    }

    void OnResize(float width, float height) override {
        if (gameInstance) {
            gameInstance->OnResize(width, height);
        }
    }

private:
    void DrawMainMenu() {
        ImGui::SetNextWindowPos({(float)Paloma::Application::Get().GetRenderer()->getLogicalSize().width / 2.0f, (float)Paloma::Application::Get().GetRenderer()->getLogicalSize().height / 2.0f}, ImGuiCond_Always, {0.5f, 0.5f});
        ImGui::Begin("Main Menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBackground);
        
        ImGui::SetWindowFontScale(3.0f);
        ImGui::TextColored({0.2f, 0.8f, 1.0f, 1.0f}, "AIR HOCKEY");
        ImGui::SetWindowFontScale(1.5f);
        ImGui::Spacing(); ImGui::Spacing(); ImGui::Spacing();

        // Стилизуем кнопки (темно-серые, при наведении - красные)
        ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor(40, 40, 40));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor(180, 40, 40));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor(220, 50, 50));

        if (ImGui::Button("Play vs Bot", {300, 60})) {
            StartPlaying();
        }
        ImGui::Spacing(); ImGui::Spacing();
        if (ImGui::Button("Play Network", {300, 60})) {
            currentState = AppState::Network;
        }

        ImGui::PopStyleColor(3);

        ImGui::End();
    }

    void DrawNetworkMenu() {
        ImGui::SetNextWindowPos({(float)Paloma::Application::Get().GetRenderer()->getLogicalSize().width / 2.0f, (float)Paloma::Application::Get().GetRenderer()->getLogicalSize().height / 2.0f}, ImGuiCond_Always, {0.5f, 0.5f});
        ImGui::Begin("Network", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize);
        
        ImGui::SetWindowFontScale(1.5f);
        ImGui::Text("MULTIPLAYER");
        ImGui::SetWindowFontScale(1.0f);
        ImGui::Separator();

        auto netState = Paloma::NetworkManager::Get().GetState();
        ImGui::TextColored({0.7f, 0.7f, 0.7f, 1.0f}, "Status: %s", Paloma::NetworkManager::Get().GetStatusMessage().c_str());

        if (netState == Paloma::NetworkState::Disconnected) {
            ImGui::InputText("Server IP", _serverIP, sizeof(_serverIP));
            ImGui::InputText("Username", _login, sizeof(_login));
            ImGui::InputText("Password", _pass, sizeof(_pass), ImGuiInputTextFlags_Password);
            
            if (ImGui::Button("Connect & Login", {300, 40})) {
                Paloma::NetworkManager::Get().Init(_serverIP, 7777);
                Paloma::NetworkManager::Get().Login(_login, _pass);
            }
        } 
        else if (netState == Paloma::NetworkState::LoggedIn) {
            ImGui::Text("Welcome, %s!", _login);
            ImGui::Text("Rating: %d", Paloma::NetworkManager::Get().GetRating());
            if (ImGui::Button("Find Match", {300, 60})) {
                Paloma::NetworkManager::Get().JoinQueue();
            }
        }
        else if (netState == Paloma::NetworkState::InQueue) {
            ImGui::TextColored({1.0f, 1.0f, 0.2f, 1.0f}, "Searching for opponent...");
            // Можно добавить анимацию загрузки здесь
        }

        ImGui::Spacing();
        if (ImGui::Button("Cancel", {300, 40})) {
            Paloma::NetworkManager::Get().Shutdown();
            currentState = AppState::MainMenu;
        }

        ImGui::End();
    }
};

} // namespace AirHockey