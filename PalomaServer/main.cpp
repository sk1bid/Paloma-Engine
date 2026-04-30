#include "ServerCore.hpp"
#include <iostream>

int main(int argc, char* argv[]) {
    int tcpPort = 7777;
    int udpPort = 7778;

    if (argc > 1) tcpPort = std::stoi(argv[1]);
    if (argc > 2) udpPort = std::stoi(argv[2]);

    std::cout << "--- Paloma Game Server v2.0 ---" << std::endl;
    
    Paloma::ServerCore server(tcpPort, udpPort);
    server.Run();

    return 0;
}
