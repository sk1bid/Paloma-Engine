#include "ServerCore.hpp"
#include <iostream>
#include <unistd.h>
#include <fcntl.h>
#include <arpa/inet.h>
#include <cstring>
#include <fstream>

namespace Paloma {

ServerCore::ServerCore(int tcpPort, int udpPort) : _tcpPort(tcpPort), _udpPort(udpPort) {
    loadDatabase();
}

ServerCore::~ServerCore() {
    Stop();
}

void ServerCore::setupSockets() {
    // 1. Настройка TCP
    _tcpListenSock = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(_tcpListenSock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    sockaddr_in tcpAddr{};
    tcpAddr.sin_family = AF_INET;
    tcpAddr.sin_addr.s_addr = INADDR_ANY;
    tcpAddr.sin_port = htons(_tcpPort);
    
    bind(_tcpListenSock, (struct sockaddr*)&tcpAddr, sizeof(tcpAddr));
    listen(_tcpListenSock, 10);
    fcntl(_tcpListenSock, F_SETFL, O_NONBLOCK); // Асинхронность

    // 2. Настройка UDP
    _udpSock = socket(AF_INET, SOCK_DGRAM, 0);
    setsockopt(_udpSock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    sockaddr_in udpAddr{};
    udpAddr.sin_family = AF_INET;
    udpAddr.sin_addr.s_addr = INADDR_ANY;
    udpAddr.sin_port = htons(_udpPort);
    
    bind(_udpSock, (struct sockaddr*)&udpAddr, sizeof(udpAddr));
    fcntl(_udpSock, F_SETFL, O_NONBLOCK);

    // Добавляем в poll
    _pollFds.push_back({_tcpListenSock, POLLIN, 0});
    _pollFds.push_back({_udpSock, POLLIN, 0});

    std::cout << "[Server] Listening TCP:" << _tcpPort << " UDP:" << _udpPort << std::endl;
}

void ServerCore::Run() {
    setupSockets();
    _running = true;

    while (_running) {
        int ret = poll(_pollFds.data(), _pollFds.size(), 100); // Тайм-аут 100мс
        if (ret < 0) break;

        for (size_t i = 0; i < _pollFds.size(); ++i) {
            if (_pollFds[i].revents & POLLIN) {
                if (_pollFds[i].fd == _tcpListenSock) {
                    handleNewTcpConnection();
                } else if (_pollFds[i].fd == _udpSock) {
                    handleUdpData();
                } else {
                    handleTcpData(_pollFds[i].fd);
                }
            }
            // Проверка на закрытие TCP сокета
            if (_pollFds[i].revents & (POLLHUP | POLLERR)) {
                std::cout << "[Server] Connection closed on FD " << _pollFds[i].fd << std::endl;
                close(_pollFds[i].fd);
                _clientBuffers.erase(_pollFds[i].fd);
                _pollFds.erase(_pollFds.begin() + i);
                --i;
            }
        }
        
        processMatchmaking();
    }
}

void ServerCore::handleNewTcpConnection() {
    sockaddr_in clientAddr;
    socklen_t addrLen = sizeof(clientAddr);
    int clientSock = accept(_tcpListenSock, (struct sockaddr*)&clientAddr, &addrLen);
    if (clientSock >= 0) {
        fcntl(clientSock, F_SETFL, O_NONBLOCK);
        _pollFds.push_back({clientSock, POLLIN, 0});
        
        // Сохраняем информацию о подключении для P2P обмена IP
        ClientInfo info;
        info.fd = clientSock;
        info.addr = clientAddr;
        _connectedClients[clientSock] = info;
        
        std::cout << "[Server] New TCP connection from " << inet_ntoa(clientAddr.sin_addr) << ":" << ntohs(clientAddr.sin_port) << std::endl;
    }
}

void ServerCore::handleTcpData(int fd) {
    char buffer[4096];
    int n = recv(fd, buffer, sizeof(buffer), 0);
    if (n > 0) {
        _clientBuffers[fd].append(buffer, n);
        
        // TCP Stream: ищем разделитель пакетов (символ новой строки)
        size_t pos;
        while ((pos = _clientBuffers[fd].find('\n')) != std::string::npos) {
            std::string packet = _clientBuffers[fd].substr(0, pos);
            _clientBuffers[fd].erase(0, pos + 1);
            
            try {
                auto j = nlohmann::json::parse(packet);
                ServerPacketType type = (ServerPacketType)j["type"].get<uint8_t>();
                
                if (type == ServerPacketType::LoginRequest) {
                    std::string user = j["user"];
                    std::string pass = j["pass"];
                    
                    bool success = false;
                    int rating = 1000;
                    
                    std::lock_guard<std::mutex> lock(_dbMutex);
                    if (_db.count(user)) {
                        if (_db[user].password == pass) {
                            success = true;
                            rating = _db[user].rating;
                        }
                    } else {
                        // Авто-регистрация
                        _db[user] = {user, pass, 1000};
                        success = true;
                        saveDatabase();
                    }
                    
                    nlohmann::json resp;
                    resp["type"] = (uint8_t)ServerPacketType::LoginResponse;
                    resp["success"] = success;
                    resp["rating"] = rating;
                    
                    std::string s = resp.dump() + "\n";
                    send(fd, s.data(), s.size(), 0);
                    
                    if (success) {
                        _connectedClients[fd].username = user;
                        std::cout << "[Server] User logged in: " << user << std::endl;
                    }
                }
                else if (type == ServerPacketType::JoinQueue) {
                    std::cout << "[Server] User joined queue: " << _connectedClients[fd].username << std::endl;
                    _matchmakingQueue.push_back(fd);
                }
            } catch (...) {
                std::cerr << "[Server] Failed to parse JSON from FD " << fd << std::endl;
            }
        }
    } else if (n == 0) {
        // Сокет закрыт будет обработан в основном цикле через POLLHUP
    }
}

void ServerCore::handleUdpData() {
    char buffer[2048];
    sockaddr_in clientAddr;
    socklen_t addrLen = sizeof(clientAddr);
    int n = recvfrom(_udpSock, buffer, sizeof(buffer), 0, (struct sockaddr*)&clientAddr, &addrLen);
    if (n > 0) {
        try {
            std::string data(buffer, n);
            auto j = nlohmann::json::parse(data);
            if (j.contains("user")) {
                std::string user = j["user"];
                // std::cout << "[Server] UDP Heartbeat from: " << user << " (" << inet_ntoa(clientAddr.sin_addr) << ":" << ntohs(clientAddr.sin_port) << ")" << std::endl;
                
                std::lock_guard<std::mutex> lock(_dbMutex);
                bool found = false;
                for (auto& [fd, info] : _connectedClients) {
                    if (info.username == user) {
                        if (ntohs(info.udpAddr.sin_port) == 0) {
                            std::cout << "[Server] UDP Port Registered for " << user << ": " << ntohs(clientAddr.sin_port) << std::endl;
                        }
                        info.udpAddr = clientAddr;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    // std::cout << "[Server] UDP Heartbeat from unknown user: " << user << std::endl;
                }
            }
        } catch (const std::exception& e) {
            std::cerr << "[Server] UDP Parse Error: " << e.what() << " | Data: " << std::string(buffer, n) << std::endl;
        }
    }
}

void ServerCore::processMatchmaking() {
    std::lock_guard<std::mutex> lock(_dbMutex);

    // Берем первых двух из очереди
    while (_matchmakingQueue.size() >= 2) {
        int fd1 = _matchmakingQueue[0];
        int fd2 = _matchmakingQueue[1];

        // Проверяем, что у обоих ЕСТЬ UDP порты
        if (!_connectedClients.count(fd1) || !_connectedClients.count(fd2) ||
            ntohs(_connectedClients[fd1].udpAddr.sin_port) == 0 || 
            ntohs(_connectedClients[fd2].udpAddr.sin_port) == 0) 
        {
            // Один из игроков еще не прислал Heartbeat. 
            // Мы не удаляем их из очереди, а просто выходим до следующего цикла.
            break; 
        }

        // Если оба готовы - создаем матч
        _matchmakingQueue.erase(_matchmakingQueue.begin(), _matchmakingQueue.begin() + 2);

        ClientInfo& c1 = _connectedClients[fd1];
        ClientInfo& c2 = _connectedClients[fd2];

        std::cout << "[Server] MATCH FOUND: " << c1.username << " vs " << c2.username << std::endl;

            auto sendMatch = [&](int toFd, ClientInfo& opponent, bool isMaster) {
                nlohmann::json msg;
                msg["type"] = (uint8_t)ServerPacketType::MatchFound;
                msg["opponent_ip"] = inet_ntoa(opponent.addr.sin_addr);
                msg["opponent_port"] = ntohs(opponent.udpAddr.sin_port); // Реальный порт!
                msg["is_master"] = isMaster;
                std::string s = msg.dump() + "\n";
                send(toFd, s.data(), s.size(), 0);
            };

            sendMatch(fd1, c2, true);  // Первый в очереди становится Хостом
            sendMatch(fd2, c1, false); // Второй становится Гостем
        }
    }

void ServerCore::Stop() {
    _running = false;
    for (auto& p : _pollFds) close(p.fd);
    _pollFds.clear();
}

void ServerCore::loadDatabase() {
    std::ifstream f("users.json");
    if (f.is_open()) {
        nlohmann::json j;
        f >> j;
        for (auto& item : j) {
            _db[item["user"]] = {item["user"], item["pass"], item["rating"]};
        }
    }
}

void ServerCore::saveDatabase() {
    nlohmann::json j = nlohmann::json::array();
    for (auto& [user, rec] : _db) {
        j.push_back({{"user", user}, {"pass", rec.password}, {"rating", rec.rating}});
    }
    std::ofstream f("users.json");
    f << j.dump(4);
}

} // namespace Paloma
