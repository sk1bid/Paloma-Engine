//
//  main.cpp
//  Paloma Engine Game
//

#include "Game.hpp"
#include "AirHockeyState.hpp"

// Временная обертка для старого AirHockeyState. 
// В будущем пользователь будет писать логику прямо здесь.
class MyGame : public Paloma::Game {
    Paloma::AirHockeyState hockeyState;

public:
    void OnStart() override {
        hockeyState.OnEnter();
    }

    void OnUpdate(float deltaTime) override {
        hockeyState.OnUpdate(deltaTime);
    }

    void OnDrawUI() override {
        hockeyState.OnDrawUI();
    }

    void OnResize(float width, float height) override {
        hockeyState.OnResize(width, height);
    }
};

int main(int argc, char *argv[]) {
    // Запускаем движок всего одной строчкой!
    return Paloma::Game::Run(new MyGame(), "Paloma Engine - Air Hockey", 1024, 768);
}
