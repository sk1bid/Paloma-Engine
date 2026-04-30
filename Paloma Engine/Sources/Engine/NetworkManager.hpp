#pragma once
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <queue>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <simd/simd.h>
#include "json.hpp"

namespace Paloma {

enum class NetworkState {
    Disconnected,
    Connecting,
    LoggedIn,
    InQueue,
    InMatch
};

enum class NetPacketType : uint8_t {
    LoginRequest = 1,
    LoginResponse = 2,
    JoinQueue = 3,
    MatchFound = 4,
    Heartbeat = 5,
    GameUpdate = 10,
    ChatMessage = 20,
    PunchHole = 30 // Для пробивки NAT
};

#pragma pack(push, 1)
struct NetPacketHeader {
    uint32_t magic = 0x50414C4F;
    NetPacketType type;
};

struct GameStatePacket {
    simd_float3 paddlePos;
    simd_float3 paddleVel;
    simd_float3 puckPos;
    simd_float3 puckVel;
    int scorePlayer;
    int scoreOpponent;
    bool isPuckInPlay; // Мастер сообщает гостю, в игре ли шайба
};
#pragma pack(pop)

class NetworkManager {
public:
    static NetworkManager& Get() {
        static NetworkManager instance;
        return instance;
    }

    ~NetworkManager() { Shutdown(); }

    void Init(const std::string& serverIP, int port);
    void Update(); 
    void Shutdown();

    void Login(const std::string& user, const std::string& pass);
    void JoinQueue();
    void SendGameUpdate(const GameStatePacket& state);
    void SendChatMessage(const std::string& message);

    NetworkState GetState() const { return _state; }
    const std::string& GetOpponentIP() const { return _opponentIP; }
    bool IsMaster() const { return _isMaster; }
    std::string GetStatusMessage() { 
        std::lock_guard<std::mutex> lock(_statusMutex);
        return _statusMsg; 
    }
    int GetRating() const { return _rating; }
    
    std::vector<std::string> GetChatHistory();
    GameStatePacket GetLastOpponentState() { 
        std::lock_guard<std::mutex> lock(_p2pMutex);
        return _lastOpponentState; 
    }

private:
    NetworkManager() = default;
    
    void udpListenLoop();
    void tcpListenLoop();
    void handlePacket(NetPacketType type, char* data, int len, sockaddr_in fromAddr, bool isTcp);

    int _udpSock = -1;
    int _tcpSock = -1;
    sockaddr_in _serverAddr;

    NetworkState _state = NetworkState::Disconnected;
    std::string _username;
    int _rating = 0;
    std::string _statusMsg = "Disconnected";
    std::mutex _statusMutex;
    
    std::string _opponentIP;
    int _opponentPort = 0;
    bool _isMaster = false;
    
    std::mutex _p2pMutex;
    GameStatePacket _lastOpponentState;
    std::vector<std::string> _chatHistory;
    std::mutex _chatMutex;

    bool _running = false;
    std::thread _udpThread;
    std::thread _tcpThread;
    std::string _tcpBuffer;
};

} // namespace Paloma
