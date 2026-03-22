//
//  main.cpp
//  Paloma Engine Game
//

#include "AirHockey/AirHockeyApp.hpp"

int main(int argc, char *argv[]) {
    // Запускаем приложение Аэрохоккея с Главным Меню
    return Paloma::Game::Run(new AirHockey::AirHockeyApp(), "Paloma Engine - Air Hockey", 1024, 768);
}
