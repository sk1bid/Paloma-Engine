#include "NetworkManager.hpp"
#include <iostream>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <netdb.h>

namespace Paloma {

void NetworkManager::Init(const std::string& serverIP, int port) {
    if (_running) return;

    {
        std::lock_guard<std::mutex> lock(_p2pMutex);
        memset(&_lastOpponentState, 0, sizeof(GameStatePacket));
    }

    // DNS Resolution (поддержка доменов и IP)
    struct addrinfo hints{}, *res;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    
    if (getaddrinfo(serverIP.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) {
        { std::lock_guard<std::mutex> lock(_statusMutex); _statusMsg = "DNS Resolution Failed!"; }
        return;
    }

    _tcpSock = socket(AF_INET, SOCK_STREAM, 0);
    if (_tcpSock < 0) {
        { std::lock_guard<std::mutex> lock(_statusMutex); _statusMsg = "Socket Creation Failed!"; }
        freeaddrinfo(res);
        return;
    }

    // Устанавливаем небольшой таймаут на подключение (2 секунды)
    struct timeval tv;
    tv.tv_sec = 2;
    tv.tv_usec = 0;
    setsockopt(_tcpSock, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tv, sizeof(tv));

    if (connect(_tcpSock, res->ai_addr, res->ai_addrlen) < 0) {
        { std::lock_guard<std::mutex> lock(_statusMutex); _statusMsg = "Server Unreachable!"; }
        close(_tcpSock);
        _tcpSock = -1;
        freeaddrinfo(res);
        return;
    }

    // Сохраняем адрес для UDP
    _serverAddr = *(struct sockaddr_in*)res->ai_addr;
    _serverAddr.sin_port = htons(port + 1); // UDP порт на сервере
    _udpSock = socket(AF_INET, SOCK_DGRAM, 0);

    freeaddrinfo(res);

    _running = true;
    _tcpThread = std::thread(&NetworkManager::tcpListenLoop, this);
    _udpThread = std::thread(&NetworkManager::udpListenLoop, this);
    _statusMsg = "Connected to " + serverIP;
}

void NetworkManager::Shutdown() {
    if (!_running) return;
    _running = false;
    if (_udpSock != -1) { close(_udpSock); _udpSock = -1; }
    if (_tcpSock != -1) { close(_tcpSock); _tcpSock = -1; }
    if (_udpThread.joinable()) _udpThread.join();
    if (_tcpThread.joinable()) _tcpThread.join();
}

void NetworkManager::Login(const std::string& user, const std::string& pass) {
    std::cout << "[Net] Sending LoginRequest for user: " << user << std::endl;
    _username = user;
    nlohmann::json j;
    j["type"] = (uint8_t)NetPacketType::LoginRequest;
    j["user"] = user;
    j["pass"] = pass;
    std::string s = j.dump() + "\n";

    send(_tcpSock, s.data(), s.size(), 0);
}

void NetworkManager::JoinQueue() {
    std::cout << "[Net] Joining Queue..." << std::endl;
    nlohmann::json j;
    j["type"] = (uint8_t)NetPacketType::JoinQueue;
    std::string s = j.dump() + "\n";
    send(_tcpSock, s.data(), s.size(), 0);
    
    _state = NetworkState::InQueue;
    _statusMsg = "Looking for opponent...";
}

void NetworkManager::SendGameUpdate(const GameStatePacket& state) {
    if (_state != NetworkState::InMatch || _opponentIP.empty()) return;

    NetPacketHeader header;
    header.type = NetPacketType::GameUpdate;

    sockaddr_in oppAddr;
    oppAddr.sin_family = AF_INET;
    oppAddr.sin_addr.s_addr = inet_addr(_opponentIP.c_str());
    oppAddr.sin_port = htons(_opponentPort);

    std::vector<char> packet(sizeof(header) + sizeof(state));
    memcpy(packet.data(), &header, sizeof(header));
    memcpy(packet.data() + sizeof(header), &state, sizeof(state));

    sendto(_udpSock, packet.data(), packet.size(), 0, (struct sockaddr*)&oppAddr, sizeof(oppAddr));
}

void NetworkManager::SendChatMessage(const std::string& message) {
    if (_state != NetworkState::InMatch || _opponentIP.empty()) return;

    std::string fullMsg = _username + ": " + message;
    
    NetPacketHeader header;
    header.type = NetPacketType::ChatMessage;

    sockaddr_in oppAddr;
    oppAddr.sin_family = AF_INET;
    oppAddr.sin_addr.s_addr = inet_addr(_opponentIP.c_str());
    oppAddr.sin_port = htons(_opponentPort);

    std::vector<char> packet(sizeof(header) + fullMsg.size());
    memcpy(packet.data(), &header, sizeof(header));
    memcpy(packet.data() + sizeof(header), fullMsg.data(), fullMsg.size());

    sendto(_udpSock, packet.data(), packet.size(), 0, (struct sockaddr*)&oppAddr, sizeof(oppAddr));

    std::lock_guard<std::mutex> lock(_chatMutex);
    _chatHistory.push_back("Me: " + message);
}

void NetworkManager::udpListenLoop() {
    char buffer[2048];
    sockaddr_in fromAddr;
    socklen_t addrLen = sizeof(fromAddr);

    while (_running) {
        int n = recvfrom(_udpSock, buffer, sizeof(buffer), 0, (struct sockaddr*)&fromAddr, &addrLen);
        if (n < (int)sizeof(NetPacketHeader)) continue;

        NetPacketHeader* header = (NetPacketHeader*)buffer;
        if (header->magic != 0x50414C4F) continue;

        handlePacket(header->type, buffer + sizeof(NetPacketHeader), n - sizeof(NetPacketHeader), fromAddr, false);
    }
}

void NetworkManager::tcpListenLoop() {
    char buffer[4096];
    while (_running) {
        int n = recv(_tcpSock, buffer, sizeof(buffer), 0);
        if (n > 0) {
            _tcpBuffer.append(buffer, n);
            size_t pos;
            while ((pos = _tcpBuffer.find('\n')) != std::string::npos) {
                std::string packet = _tcpBuffer.substr(0, pos);
                _tcpBuffer.erase(0, pos + 1);
                
                try {
                    auto j = nlohmann::json::parse(packet);
                    NetPacketType type = (NetPacketType)j["type"].get<uint8_t>();
                    sockaddr_in dummyAddr{};
                    handlePacket(type, (char*)packet.data(), packet.size(), dummyAddr, true);
                } catch (...) {
                    std::cerr << "[Net] Failed to parse TCP JSON" << std::endl;
                }
            }
        } else if (n <= 0) {
            if (_running) {
                std::lock_guard<std::mutex> lock(_statusMutex);
                _statusMsg = "Disconnected from server";
            }
            break;
        }
    }
}

void NetworkManager::handlePacket(NetPacketType type, char* data, int len, sockaddr_in fromAddr, bool isTcp) {
    try {
        switch (type) {
            case NetPacketType::LoginResponse: {
                std::cout << "[Net] Received LoginResponse" << std::endl;
                auto j = nlohmann::json::parse(std::string(data, len));
                if (j["success"].get<bool>()) {
                    _state = NetworkState::LoggedIn;
                    _rating = j["rating"].get<int>();
                    { std::lock_guard<std::mutex> lock(_statusMutex); _statusMsg = "Welcome, " + _username + "! Rating: " + std::to_string(_rating); }
                } else {
                    { std::lock_guard<std::mutex> lock(_statusMutex); _statusMsg = "Login Failed!"; }
                }
                break;
            }
            case NetPacketType::MatchFound: {
                std::cout << "[Net] Received MatchFound!" << std::endl;
                auto j = nlohmann::json::parse(std::string(data, len));
                _opponentIP = j["opponent_ip"].get<std::string>();
                _opponentPort = j["opponent_port"].get<int>();
                _isMaster = j["is_master"].get<bool>();
                _state = NetworkState::InMatch;
                { std::lock_guard<std::mutex> lock(_statusMutex); _statusMsg = "Match Found! Opponent: " + _opponentIP + ":" + std::to_string(_opponentPort); }
                
                // Сбрасываем старые сообщения
                {
                    std::lock_guard<std::mutex> lock(_chatMutex);
                    _chatHistory.clear();
                    _chatHistory.push_back("--- Match Started ---");
                }
                break;
            }
            case NetPacketType::GameUpdate: {
                if (len == (int)sizeof(GameStatePacket)) {
                    // Обновляем актуальный порт оппонента (динамическая пробивка NAT)
                    _opponentPort = ntohs(fromAddr.sin_port);
                    
                    std::lock_guard<std::mutex> lock(_p2pMutex);
                    memcpy(&_lastOpponentState, data, sizeof(GameStatePacket));
                }
                break;
            }
            case NetPacketType::ChatMessage: {
                std::string msg(data, len);
                std::lock_guard<std::mutex> lock(_chatMutex);
                _chatHistory.push_back(msg);
                break;
            }
            case NetPacketType::PunchHole: {
                // Пакет получен, порт в NAT открыт
                _opponentPort = ntohs(fromAddr.sin_port);
                break;
            }
            default: break;
        }
    } catch (...) {
        _statusMsg = "Network Error: Invalid Packet";
    }
}

std::vector<std::string> NetworkManager::GetChatHistory() {
    std::lock_guard<std::mutex> lock(_chatMutex);
    return _chatHistory;
}

void NetworkManager::Update() {
    static auto lastHeartbeat = std::chrono::steady_clock::now();
    static auto lastPunch = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();

    // Heartbeat серверу (раз в 3 сек, чтобы не таймаутнуло)
    if (std::chrono::duration_cast<std::chrono::seconds>(now - lastHeartbeat).count() > 3) {
        if (_state != NetworkState::Disconnected) {
            nlohmann::json j;
            j["user"] = _username;
            std::string s = j.dump();
            sendto(_udpSock, s.data(), s.size(), 0, (struct sockaddr*)&_serverAddr, sizeof(_serverAddr));
        }
        lastHeartbeat = now;
    }

    // Hole Punching (пробивка NAT) - шлем оппоненту пустые пакеты каждые 500мс
    if (_state == NetworkState::InMatch && std::chrono::duration_cast<std::chrono::milliseconds>(now - lastPunch).count() > 500) {
        NetPacketHeader header;
        header.type = NetPacketType::PunchHole;
        
        sockaddr_in oppAddr;
        oppAddr.sin_family = AF_INET;
        oppAddr.sin_addr.s_addr = inet_addr(_opponentIP.c_str());
        oppAddr.sin_port = htons(_opponentPort);
        
        sendto(_udpSock, &header, sizeof(header), 0, (struct sockaddr*)&oppAddr, sizeof(oppAddr));
        lastPunch = now;
    }
}

} // namespace Paloma
