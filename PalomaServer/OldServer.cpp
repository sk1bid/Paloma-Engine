#include <iostream>
#include <vector>
#include <string>
#include <map>
#include <queue>
#include <thread>
#include <mutex>
#include <chrono>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include "Paloma Engine/Libs/json.hpp"
#include <fstream>

using json = nlohmann::json;

// --- Протокол (упрощенная версия для сервера) ---
enum class PacketType : uint8_t {
    LoginRequest = 1,
    LoginResponse = 2,
    JoinQueue = 3,
    MatchFound = 4,
    Heartbeat = 5,
    UpdateRating = 6
};

#pragma pack(push, 1)
struct PacketHeader {
    uint32_t magic = 0x50414C4F;
    PacketType type;
};
#pragma pack(pop)

// --- Данные пользователя ---
struct UserData {
    std::string password;
    int rating = 1000;
};

struct ConnectedClient {
    sockaddr_in addr;
    std::string username;
    std::chrono::steady_clock::time_point lastSeen;
    bool inQueue = false;
};

class AirHockeyServer {
public:
    AirHockeyServer(int port) : _port(port) {
        loadRatings();
    }

    void Run() {
        _sockfd = socket(AF_INET, SOCK_DGRAM, 0);
        if (_sockfd < 0) {
            perror("Socket creation failed");
            return;
        }

        sockaddr_in serverAddr{};
        serverAddr.sin_family = AF_INET;
        serverAddr.sin_addr.s_addr = INADDR_ANY;
        serverAddr.sin_port = htons(_port);

        if (bind(_sockfd, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
            perror("Bind failed");
            return;
        }

        std::cout << "Air Hockey Server started on port " << _port << std::endl;
        std::cout << "Parallel logic thread starting..." << std::endl;

        // Поток логики (асинхронная обработка очереди и таймаутов)
        _logicActive = true;
        _logicThread = std::thread(&AirHockeyServer::logicLoop, this);

        mainLoop();
    }

    ~AirHockeyServer() {
        _logicActive = false;
        if (_logicThread.joinable()) _logicThread.join();
        close(_sockfd);
    }

private:
    int _port;
    int _sockfd;
    std::thread _logicThread;
    bool _logicActive = false;
    std::mutex _clientsMutex;

    std::map<std::string, UserData> _database; // username -> data
    std::map<std::string, ConnectedClient> _activeClients; // IP:Port -> Client
    std::queue<std::string> _matchmakingQueue; // IP:Port queue

    void mainLoop() {
        char buffer[2048];
        sockaddr_in clientAddr;
        socklen_t addrLen = sizeof(clientAddr);

        while (true) {
            int n = recvfrom(_sockfd, buffer, sizeof(buffer), 0, (struct sockaddr*)&clientAddr, &addrLen);
            if (n < sizeof(PacketHeader)) continue;

            PacketHeader* header = (PacketHeader*)buffer;
            if (header->magic != 0x50414C4F) continue;

            std::string clientKey = std::string(inet_ntoa(clientAddr.sin_addr)) + ":" + std::to_string(ntohs(clientAddr.sin_port));
            
            handlePacket(clientKey, clientAddr, header->type, buffer + sizeof(PacketHeader), n - sizeof(PacketHeader));
        }
    }

    void handlePacket(const std::string& key, sockaddr_in addr, PacketType type, char* data, int len) {
        std::lock_guard<std::mutex> lock(_clientsMutex);

        // Обновляем время последней активности
        if (_activeClients.count(key)) {
            _activeClients[key].lastSeen = std::chrono::steady_clock::now();
        }

        switch (type) {
            case PacketType::LoginRequest: {
                try {
                    auto j = json::parse(std::string(data, len));
                    std::string user = j["user"];
                    std::string pass = j["pass"];

                    bool success = false;
                    int rating = 1000;

                    if (_database.count(user)) {
                        if (_database[user].password == pass) {
                            success = true;
                            rating = _database[user].rating;
                        }
                    } else {
                        // Регистрация нового пользователя
                        _database[user] = {pass, 1000};
                        success = true;
                        saveRatings();
                    }

                    if (success) {
                        _activeClients[key] = {addr, user, std::chrono::steady_clock::now(), false};
                        std::cout << "User logged in: " << user << " (" << key << ")" << std::endl;
                    }

                    sendLoginResponse(addr, success, rating);
                } catch (...) {
                    std::cerr << "Invalid JSON in LoginRequest from " << key << std::endl;
                }
                break;
            }
            case PacketType::JoinQueue: {
                if (_activeClients.count(key) && !_activeClients[key].inQueue) {
                    _activeClients[key].inQueue = true;
                    _matchmakingQueue.push(key);
                    std::cout << "User joined queue: " << _activeClients[key].username << std::endl;
                }
                break;
            }
            case PacketType::Heartbeat: {
                // Просто обновили lastSeen выше
                break;
            }
            default: break;
        }
    }

    void logicLoop() {
        while (_logicActive) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            std::lock_guard<std::mutex> lock(_clientsMutex);

            // 1. Матчмейкинг (создание пар)
            while (_matchmakingQueue.size() >= 2) {
                std::string key1 = _matchmakingQueue.front(); _matchmakingQueue.pop();
                std::string key2 = _matchmakingQueue.front(); _matchmakingQueue.pop();

                if (_activeClients.count(key1) && _activeClients.count(key2)) {
                    createMatch(key1, key2);
                }
            }

            // 2. Проверка таймаутов (15 секунд)
            auto now = std::chrono::steady_clock::now();
            for (auto it = _activeClients.begin(); it != _activeClients.end(); ) {
                if (std::chrono::duration_cast<std::chrono::seconds>(now - it->second.lastSeen).count() > 15) {
                    std::cout << "Client timeout: " << it->second.username << std::endl;
                    it = _activeClients.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }

    void createMatch(const std::string& key1, const std::string& key2) {
        ConnectedClient& c1 = _activeClients[key1];
        ConnectedClient& c2 = _activeClients[key2];

        std::cout << "MATCH FOUND: " << c1.username << " vs " << c2.username << std::endl;

        // Отправляем пакет MatchFound обоим игрокам
        // Пакет содержит IP и Порт оппонента для установления прямой TCP связи (Чат) и UDP (Игра)
        sendMatchReady(c1.addr, c2.addr, true);  // Игрок 1 (Мастер/Сервер для этой пары)
        sendMatchReady(c2.addr, c1.addr, false); // Игрок 2 (Клиент)
        
        c1.inQueue = false;
        c2.inQueue = false;
    }

    void sendLoginResponse(sockaddr_in addr, bool success, int rating) {
        PacketHeader header;
        header.type = PacketType::LoginResponse;
        
        json j;
        j["success"] = success;
        j["rating"] = rating;
        std::string s = j.dump();

        std::vector<char> packet(sizeof(header) + s.size());
        memcpy(packet.data(), &header, sizeof(header));
        memcpy(packet.data() + sizeof(header), s.data(), s.size());

        sendto(_sockfd, packet.data(), packet.size(), 0, (struct sockaddr*)&addr, sizeof(addr));
    }

    void sendMatchReady(sockaddr_in toAddr, sockaddr_in opponentAddr, bool isMaster) {
        PacketHeader header;
        header.type = PacketType::MatchFound;

        json j;
        j["opponent_ip"] = inet_ntoa(opponentAddr.sin_addr);
        j["opponent_port"] = ntohs(opponentAddr.sin_port);
        j["is_master"] = isMaster; // Кто будет слушать TCP порт, а кто подключаться
        
        std::string s = j.dump();
        std::vector<char> packet(sizeof(header) + s.size());
        memcpy(packet.data(), &header, sizeof(header));
        memcpy(packet.data() + sizeof(header), s.data(), s.size());

        sendto(_sockfd, packet.data(), packet.size(), 0, (struct sockaddr*)&toAddr, sizeof(toAddr));
    }

    void loadRatings() {
        std::ifstream f("ratings.json");
        if (f.is_open()) {
            json j;
            f >> j;
            for (auto& [user, data] : j.items()) {
                _database[user] = {data["pass"], data["rating"]};
            }
        }
    }

    void saveRatings() {
        json j;
        for (auto& [user, data] : _database) {
            j[user] = {{"pass", data.password}, {"rating", data.rating}};
        }
        std::ofstream f("ratings.json");
        f << j.dump(4);
    }
};

int main() {
    AirHockeyServer server(7777);
    server.Run();
    return 0;
}
