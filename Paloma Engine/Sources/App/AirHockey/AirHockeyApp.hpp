//
//  AirHockeyApp.hpp
//  Paloma Engine
//

#pragma once
#include "Paloma.hpp"
#include "Application.hpp"
#include "VsBotGame.hpp"
#include "imgui.h"

namespace AirHockey {

enum class AppState {
    MainMenu,
    Playing,
    Network
};

class AirHockeyApp : public Paloma::Game {
    AppState currentState = AppState::MainMenu;
    Paloma::VsBotGame* gameInstance = nullptr;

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
            // Передаем управление игроку
            gameInstance->SetBotVsBot(false);
            gameInstance->ResetMatch();
            currentState = AppState::Playing;
        }
    }

    void StopPlaying() {
        if (gameInstance) {
            // Возвращаем управление боту
            gameInstance->SetBotVsBot(true);
            gameInstance->ResetMatch();
        }
        Paloma::Input::SetMouseCaptured(false);
        currentState = AppState::MainMenu;
    }

    void OnUpdate(float deltaTime) override {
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
        
        ImGui::SetWindowFontScale(2.0f);
        ImGui::Text("Network Game");
        ImGui::SetWindowFontScale(1.0f);
        ImGui::TextColored({1.0f, 0.8f, 0.2f, 1.0f}, "Multiplayer coming soon...");
        ImGui::Spacing(); ImGui::Spacing();

        if (ImGui::Button("Host Game", {200, 40})) {
            // TODO: Запуск сервера
        }
        if (ImGui::Button("Join Game", {200, 40})) {
            // TODO: Подключение к серверу
        }
        
        ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();

        if (ImGui::Button("Back to Menu", {200, 40})) {
            currentState = AppState::MainMenu;
        }

        ImGui::End();
    }
};

} // namespace AirHockey