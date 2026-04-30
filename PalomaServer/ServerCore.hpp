#pragma once
#include <string>
#include <vector>
#include <map>
#include <netinet/in.h>
#include <poll.h>
#include <mutex>
#include "json.hpp"

namespace Paloma {

enum class ServerPacketType : uint8_t {
    LoginRequest = 1,
    LoginResponse = 2,
    JoinQueue = 3,
    MatchFound = 4,
    UpdateRating = 5,
    Heartbeat = 6
};

struct UserRecord {
    std::string username;
    std::string password;
    int rating = 1000;
};

struct ClientInfo {
    int fd;
    sockaddr_in addr;
    sockaddr_in udpAddr; // Реальный внешний UDP адрес и порт
    std::string username;
};

class ServerCore {
public:
    ServerCore(int tcpPort, int udpPort);
    ~ServerCore();

    void Run();
    void Stop();

private:
    void setupSockets();
    void handleNewTcpConnection();
    void handleTcpData(int fd);
    void handleUdpData();
    
    void processMatchmaking();
    void saveDatabase();
    void loadDatabase();

    int _tcpListenSock = -1;
    int _udpSock = -1;
    int _tcpPort;
    int _udpPort;
    bool _running = false;

    std::vector<pollfd> _pollFds;
    std::map<int, std::string> _clientBuffers; 
    std::map<int, ClientInfo> _connectedClients; // FD -> Данные клиента
    
    std::map<std::string, UserRecord> _db;
    std::vector<int> _matchmakingQueue; // Список FD клиентов в очереди
    
    std::mutex _dbMutex;
};

} // namespace Paloma
