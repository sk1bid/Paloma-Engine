#include "NetworkGame.hpp"
#include "World.hpp"
#include "ResourceManager.hpp"
#include "Application.hpp"
#include "Input.hpp"
#include "imgui.h"
#include <iostream>
#include <algorithm>
#include <chrono>

struct Timer {
    std::chrono::high_resolution_clock::time_point start;
    Timer() { start = std::chrono::high_resolution_clock::now(); }
    double elapsedMs() {
        auto now = std::chrono::high_resolution_clock::now();
        return std::chrono::duration<double, std::milli>(now - start).count();
    }
};

namespace Paloma {

NetworkGame::~NetworkGame() {
    if (_p2pChatSock != -1) close(_p2pChatSock);
    if (_p2pListenSock != -1) close(_p2pListenSock);
}

void NetworkGame::OnEnter() {
    _isMaster = NetworkManager::Get().IsMaster();
    std::cout << "[NetGame] Started as " << (_isMaster ? "MASTER" : "GUEST") << std::endl;

    auto* pRenderer = Application::Get().GetRenderer();
    auto* pBundle = NS::Bundle::mainBundle();

    Input::SetMouseCaptured(false);
    
    CGSize logicalSize = pRenderer->getLogicalSize();
    _virtualMousePos = {(float)logicalSize.width / 2.0f, (float)logicalSize.height / 2.0f};

    auto getPath = [&](const char* name, const char* ext) -> std::string {
        auto* pathNS = pBundle->pathForResource(NS::String::string(name, NS::UTF8StringEncoding),
                                                NS::String::string(ext, NS::UTF8StringEncoding));
        return pathNS ? pathNS->utf8String() : "";
    };

    _cameraTarget = {0, 0, 0};

    // 1. Сначала СТРОИМ арену, чтобы сущности _paddle и _puck были созданы
    buildArena();
    setupP2PChat();

    // 2. Только потом запускаем асинхронную загрузку неба
    pRenderer->setResourcesReady(false);
    World::Get().SetEnvironment(getPath("kloppenheim_06_4k", "hdr"), 1.0f, [this, pRenderer]() {
        _hasPreparedResources = true;
        pRenderer->setResourcesReady(true);
        pRenderer->setLoadingProgress(1.0f);
        resetPuck(false); // Теперь это безопасно
    });

    // Регистрация контактов (для вибрации и звуков)
    World::Get().GetPhysics().SetContactCallback([this](entt::entity e1, entt::entity e2) {
        bool isPuck = (e1 == (entt::entity)_puck || e2 == (entt::entity)_puck);
        bool isPaddle = (e1 == (entt::entity)_paddle || e2 == (entt::entity)_paddle);
        
        if (isPuck && isPaddle) {
            Input::TriggerHapticFeedback();
        }
    });

    _camera.position = _isMaster ? (simd_float3){0, 12.4f, 17.5f} : (simd_float3){0, 12.4f, -17.5f};
    _camera.fieldOfViewDegrees = 60.0f;
    _camera.nearZ = 0.1f;
    _camera.farZ = 100.0f;
    _cameraTarget = {0, 0, 0};
}

void NetworkGame::buildArena() {
    auto tableMat = ResourceManager::Get().CreateMaterialPBR({0.9f, 0.9f, 0.9f}, 0.1f, 0.1f, "Table");
    auto borderMat = ResourceManager::Get().CreateMaterialPBR({0.2f, 0.2f, 0.8f}, 0.5f, 0.0f, "Border");
    auto puckMat = ResourceManager::Get().CreateMaterialPBR({0.1f, 0.1f, 0.1f}, 0.3f, 0.0f, "Puck");
    auto paddleMat = ResourceManager::Get().CreateMaterialPBR({0.8f, 0.1f, 0.1f}, 0.5f, 0.0f, "Paddle");
    auto opponentMat = ResourceManager::Get().CreateMaterialPBR({0.1f, 0.8f, 0.1f}, 0.5f, 0.0f, "Opponent");

    // Стол
    World::Get().SpawnCube({0, -0.5f, 0}, {10, 1, 20}, "Table")
        .SetMaterial(tableMat)
        .AddPhysicsBox({5.0f, 0.5f, 10.0f}, JPH::EMotionType::Static, 0.1f, 0.0f);

    // Бортики (Возвращаем оригинальные изящные размеры)
    World::Get().SpawnCube({-5.25f, 0.5f, 0}, {0.5f, 1.0f, 20.0f}, "BorderL")
        .SetMaterial(borderMat).AddPhysicsBox({0.25f, 0.5f, 10.0f}, JPH::EMotionType::Static, _borderRestitution, 0.0f); 
    
    World::Get().SpawnCube({5.25f, 0.5f, 0}, {0.5f, 1.0f, 20.0f}, "BorderR")
        .SetMaterial(borderMat).AddPhysicsBox({0.25f, 0.5f, 10.0f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);

    World::Get().SpawnCube({-3.75f, 0.5f, -10.25f}, {3.5f, 1.0f, 0.5f}, "BorderTL")
        .SetMaterial(borderMat).AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);
    World::Get().SpawnCube({3.75f, 0.5f, -10.25f}, {3.5f, 1.0f, 0.5f}, "BorderTR")
        .SetMaterial(borderMat).AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);

    World::Get().SpawnCube({-3.75f, 0.5f, 10.25f}, {3.5f, 1.0f, 0.5f}, "BorderBL")
        .SetMaterial(borderMat).AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);
    World::Get().SpawnCube({3.75f, 0.5f, 10.25f}, {3.5f, 1.0f, 0.5f}, "BorderBR")
        .SetMaterial(borderMat).AddPhysicsBox({1.75f, 0.5f, 0.25f}, JPH::EMotionType::Static, _borderRestitution, 0.0f);

    // ШАЙБА
    _puck = World::Get().SpawnCylinder({0, 0.1f, 0.0f}, 0.4f, 0.4f, 0.2f, 32, "Puck")
        .SetMaterial(puckMat);
        
    if (_isMaster) {
        _puck.AddPhysicsCylinder(0.4f, 0.2f, JPH::EMotionType::Dynamic, _puckRestitution, 0.0f)
            .SetAllowedDOFs(true, false, true, false, false, false)
            .SetMotionQuality(true);
    } else {
        _puck.AddPhysicsCylinder(0.4f, 0.2f, JPH::EMotionType::Kinematic, _puckRestitution, 0.0f)
            .SetAllowedDOFs(true, false, true, false, false, false);
    }

    // БИТЫ
    float myZ = _isMaster ? 7.5f : -7.5f;
    float oppZ = _isMaster ? -7.5f : 7.5f;

    // Своя бита - ЗЕЛЕНАЯ
    auto myMat = ResourceManager::Get().CreateMaterialPBR({0.1f, 0.8f, 0.1f}, 0.5f, 0.0f, "MyPaddle");
    // Чужая бита - КРАСНАЯ
    auto oppMat = ResourceManager::Get().CreateMaterialPBR({0.8f, 0.1f, 0.1f}, 0.5f, 0.0f, "OppPaddle");

    _paddle = World::Get().SpawnCylinder({0, 0.2f, myZ}, 0.6f, 0.6f, 0.4f, 32, "Paddle")
        .SetMaterial(myMat)
        .AddPhysicsCylinder(0.6f, 1.0f, JPH::EMotionType::Kinematic, _paddleRestitution, 0.0f) 
        .SetAllowedDOFs(true, false, true, false, false, false)
        .SetMotionQuality(true);

    _opponentPaddle = World::Get().SpawnCylinder({0, 0.2f, oppZ}, 0.6f, 0.6f, 0.4f, 32, "OpponentPaddle")
        .SetMaterial(oppMat)
        .AddPhysicsCylinder(0.6f, 1.0f, JPH::EMotionType::Kinematic, _paddleRestitution, 0.0f) 
        .SetAllowedDOFs(true, false, true, false, false, false)
        .SetMotionQuality(true);
}

void NetworkGame::resetPuck(bool playerScored) {
    _isPuckInPlay = true;
    _puckTimer = 0.0f;
    _stuckTimer = 0.0f;
    
    auto& bi = World::Get().GetPhysics().GetBodyInterface();

    // Позиции зависят от РОЛИ
    float startZ = _isMaster ? 7.5f : -7.5f;
    float oppZ = _isMaster ? -7.5f : 7.5f;

    simd_float3 playerStartPos = {0, 0.2f, startZ};
simd_float3 opponentStartPos = {0, 0.2f, oppZ};

if (_paddle.IsValid()) {
    _paddle.SetPosition(playerStartPos);
    _paddle.SetLinearVelocity({0, 0, 0});
    if (_paddle.Has<RigidBodyComponent>()) {
        bi.SetPosition(_paddle.Get<RigidBodyComponent>().bodyID, JPH::RVec3(playerStartPos.x, playerStartPos.y, playerStartPos.z), JPH::EActivation::Activate);
        bi.SetLinearVelocity(_paddle.Get<RigidBodyComponent>().bodyID, JPH::Vec3::sZero());
    }
}


    if (_opponentPaddle.IsValid()) {
        _opponentPaddle.SetPosition(opponentStartPos);
        _opponentPaddle.SetLinearVelocity({0, 0, 0});
        if (_opponentPaddle.Has<RigidBodyComponent>()) {
            bi.SetPosition(_opponentPaddle.Get<RigidBodyComponent>().bodyID, JPH::RVec3(opponentStartPos.x, opponentStartPos.y, opponentStartPos.z), JPH::EActivation::Activate);
            bi.SetLinearVelocity(_opponentPaddle.Get<RigidBodyComponent>().bodyID, JPH::Vec3::sZero());
        }
    }

    // Сброс виртуальной мыши, чтобы бита не прыгнула назад к старому курсору
    CGSize logicalSize = Application::Get().GetRenderer()->getLogicalSize();
    simd_float2 screenSize = {(float)logicalSize.width, (float)logicalSize.height};
    
    // Проецируем 3D позицию биты обратно на 2D экран для корректного сброса курсора
    matrix_float4x4 projection = _camera.projectionMatrix(screenSize.x / screenSize.y);
    matrix_float4x4 view = _camera.viewMatrix();
    matrix_float4x4 viewProj = matrix_multiply(projection, view);
    simd_float4 posClip = matrix_multiply(viewProj, (simd_float4){playerStartPos.x, playerStartPos.y, playerStartPos.z, 1.0f});
    if (std::abs(posClip.w) > 0.0001f) {
        simd_float2 ndc = {posClip.x / posClip.w, posClip.y / posClip.w};
        _virtualMousePos.x = (ndc.x * 0.5f + 0.5f) * screenSize.x;
        _virtualMousePos.y = (1.0f - (ndc.y * 0.5f + 0.5f)) * screenSize.y;
    }

    // Спавн шайбы (немного дальше от бит, чтобы было место для замаха)
    simd_float3 spawnPos = {0, 0.1f, playerScored ? -6.0f : 6.0f};
    if (_puck.IsValid()) {
        _puck.SetPosition(spawnPos);
        
        if (_puck.Has<RigidBodyComponent>()) {
            auto& rb = _puck.Get<RigidBodyComponent>();
            
            // Убираем пинок: шайба теперь стоит неподвижно при спавне
            bi.SetLinearAndAngularVelocity(rb.bodyID, JPH::Vec3::sZero(), JPH::Vec3::sZero());
            bi.SetPosition(rb.bodyID, JPH::RVec3(spawnPos.x, 0.1f, spawnPos.z), JPH::EActivation::Activate);
            bi.ActivateBody(rb.bodyID);
        }
    }
}

void NetworkGame::OnUpdate(float deltaTime) {
    if (!_hasPreparedResources) return;

    // 1. Обработка P2P чата
    if (_isMaster && _p2pChatSock == -1) {
        sockaddr_in clientAddr; socklen_t len = sizeof(clientAddr);
        int sock = accept(_p2pListenSock, (struct sockaddr*)&clientAddr, &len);
        if (sock >= 0) {
            _p2pChatSock = sock;
            fcntl(_p2pChatSock, F_SETFL, O_NONBLOCK);
            std::cout << "[P2P] Guest connected to chat!" << std::endl;
        }
    }
    
    if (_p2pChatSock != -1) {
        char buf[256];
        int n = recv(_p2pChatSock, buf, sizeof(buf)-1, 0);
        if (n > 0) {
            buf[n] = 0;
            NetworkManager::Get().SendChatMessage(buf); 
        }
    }

    Timer logicTimer;

    if (_isPuckInPlay && _isMaster) {
        simd_float3 puckPos = _puck.GetPosition();
        
        // ОГРАНИЧЕНИЕ СКОРОСТИ И ТАЙМЕР ЗАСТОЯ
        if (_puck.Has<RigidBodyComponent>()) {
            auto& rb = _puck.Get<RigidBodyComponent>();
            auto& bi = World::Get().GetPhysics().GetBodyInterface();
            JPH::Vec3 velocity = bi.GetLinearVelocity(rb.bodyID);
            
            float speedSq = velocity.LengthSq();
            float maxPuckVel = _maxPuckSpeed; 
            
            if (speedSq > maxPuckVel * maxPuckVel) {
                bi.SetLinearVelocity(rb.bodyID, velocity.Normalized() * maxPuckVel);
            }
            
            // Таймер застоя (если шайба еле ползет или стоит по центру)
            if (speedSq < 2.0f) {
                _stuckTimer += deltaTime;
                if (_stuckTimer > 2.0f) { // Стоит больше 2 секунд
                    _stuckTimer = 0.0f;
                    // Даем случайный пинок
                    float randomX = ((float)rand() / RAND_MAX - 0.5f) * 10.0f;
                    float randomZ = ((float)rand() / RAND_MAX - 0.5f) * 10.0f;
                    bi.AddImpulse(rb.bodyID, JPH::Vec3(randomX, 0.0f, randomZ));
                }
            } else {
                _stuckTimer = 0.0f;
            }

            // ГОЛЫ: Мастер на Z+ (снизу), Гость на Z- (сверху)
            if (puckPos.z < -10.4f) { 
                _playerScore++; // Мастер забил (улетело к Гостю)
                _isPuckInPlay = false; 
                _puckTimer = 0.0f; 
                _lastGoalByPlayer = true; 
                
                // Мгновенно прячем шайбу
                _puck.SetPosition({0, -5.0f, 0});
                bi.SetPosition(rb.bodyID, JPH::RVec3(0, -5.0f, 0), JPH::EActivation::DontActivate);
                bi.SetLinearVelocity(rb.bodyID, JPH::Vec3::sZero());
            }
            else if (puckPos.z > 10.4f) { 
                _opponentScore++; // Гость забил (улетело за спину Мастеру)
                _isPuckInPlay = false; 
                _puckTimer = 0.0f; 
                _lastGoalByPlayer = false; 

                // Мгновенно прячем шайбу
                _puck.SetPosition({0, -5.0f, 0});
                bi.SetPosition(rb.bodyID, JPH::RVec3(0, -5.0f, 0), JPH::EActivation::DontActivate);
                bi.SetLinearVelocity(rb.bodyID, JPH::Vec3::sZero());
            }
        }
    }

    if (!_isPuckInPlay) {
        _puckTimer += deltaTime;
        if (_puckTimer > 2.0f) {
            resetPuck(_lastGoalByPlayer);
        }
    }

    if (Input::IsKeyPressed(Key::Escape)) Input::SetMouseCaptured(false);
    
    // Захватываем мышь, если кликнули по игре и UI не был задет
    if (Input::IsMouseButtonPressed(0) && !ImGui::GetIO().WantCaptureMouse) {
        Input::SetMouseCaptured(true);
    }
    
    bool isCaptured = Input::IsMouseCaptured();
    CGSize logicalSize = Application::Get().GetRenderer()->getLogicalSize();
    simd_float2 screenSize = {(float)logicalSize.width, (float)logicalSize.height};

    // Обновляем параметры физики из UI
    if (_puck.Has<RigidBodyComponent>()) {
        auto& rb = _puck.Get<RigidBodyComponent>();
        World::Get().GetPhysics().GetBodyInterface().SetRestitution(rb.bodyID, _puckRestitution);
    }

    // СИНХРОНИЗАЦИЯ: При захвате мыши приклеиваем виртуальный курсор к бите
    if (isCaptured && !_wasMouseCaptured) {
        simd_float3 paddlePos = _paddle.GetPosition();
        matrix_float4x4 projection = _camera.projectionMatrix((float)logicalSize.width / (float)logicalSize.height);
        matrix_float4x4 view = _camera.viewMatrix();
        matrix_float4x4 viewProj = matrix_multiply(projection, view);
        simd_float4 posClip = matrix_multiply(viewProj, (simd_float4){paddlePos.x, paddlePos.y, paddlePos.z, 1.0f});
        if (std::abs(posClip.w) > 0.0001f) {
            simd_float2 ndc = {posClip.x / posClip.w, posClip.y / posClip.w};
            _virtualMousePos.x = (ndc.x * 0.5f + 0.5f) * screenSize.x;
            _virtualMousePos.y = (1.0f - (ndc.y * 0.5f + 0.5f)) * screenSize.y;
            Input::ResetMouseDelta();
        }
    }
    
    // ПРИ ВЫХОДЕ ИЗ ЗАХВАТА: Останавливаем биту
    if (!isCaptured && _wasMouseCaptured) {
        _paddle.SetLinearVelocity({0, 0, 0});
    }

    _wasMouseCaptured = isCaptured;

    // Управление битой (только если мышь захвачена)
    if (isCaptured) {
        simd_float2 delta = Input::GetMouseDelta();
            _virtualMousePos.x += delta.x; 
            _virtualMousePos.y += delta.y;
            _virtualMousePos.x = std::clamp(_virtualMousePos.x, 0.0f, screenSize.x);
            _virtualMousePos.y = std::clamp(_virtualMousePos.y, 0.0f, screenSize.y);

            simd_float3 rayOrigin, rayDir;
            _camera.getScreenToWorldRay(_virtualMousePos, screenSize, rayOrigin, rayDir);
            
            if (std::abs(rayDir.y) > 0.0001f) {
                float t = (0.2f - rayOrigin.y) / rayDir.y;
                if (t > 0) {
                    simd_float3 targetPos = rayOrigin + t * rayDir;
                    targetPos.x = std::clamp(targetPos.x, -4.38f, 4.38f);
                    
                    // Каждый игрок может двигаться только на своей половине поля
                    if (_isMaster) {
                        targetPos.z = std::clamp(targetPos.z, 0.62f, 9.38f);
                    } else {
                        targetPos.z = std::clamp(targetPos.z, -9.38f, -0.62f);
                    }
                    
                    targetPos.y = 0.2f;
                    
                    simd_float3 currentPos = _paddle.GetPosition();
                    if (deltaTime > 0.0001f) {
                        simd_float3 velocity = (targetPos - currentPos) / deltaTime;
                        
                        // ФИЛЬТР "ЛИПКОСТИ": Если мы у края и давим в стену - обнуляем эту часть скорости
                        if ((currentPos.x >= 4.37f && velocity.x > 0) || (currentPos.x <= -4.37f && velocity.x < 0)) {
                            velocity.x = 0;
                        }
                        if ((currentPos.z >= 9.37f && velocity.z > 0) || (currentPos.z <= 0.63f && velocity.z < 0)) {
                            velocity.z = 0;
                        }

                        float maxVel = 120.0f;
                        float speedSq = velocity.x * velocity.x + velocity.z * velocity.z;
                        if (speedSq > maxVel * maxVel) {
                            velocity = (velocity / std::sqrt(speedSq)) * maxVel;
                        }
                        _paddle.SetLinearVelocity(velocity);
                    }
                }
            }
        } else {
            _paddle.SetLinearVelocity({0, 0, 0});
        }

    syncNetwork();

    _logicTime = (float)logicTimer.elapsedMs();

    Timer physTimer;
    World::Get().Update(deltaTime);
    _physicsTime = (float)physTimer.elapsedMs();

    // Стандартная позиция камеры для игрока
    _camera.position = _isMaster ? (simd_float3){0, 12.4f, 17.5f} : (simd_float3){0, 12.4f, -17.5f};

    Input::ResetMouseDelta();
    _camera.setTransform(simd_inverse(matrix_look_at_right_hand(_camera.position, _cameraTarget, (simd_float3){0,1,0})));
    
    CameraData camData;
    camData.viewMatrix = _camera.viewMatrix(); camData.position = _camera.position;
    camData.fov = _camera.fieldOfViewDegrees; camData.nearZ = _camera.nearZ; camData.farZ = _camera.farZ;
    World::Get().SetMainCamera(&camData);

    Timer renderTimer;
    World::Get().Render(Application::Get().GetRenderer());
    _renderTime = (float)renderTimer.elapsedMs();
}

void NetworkGame::setupP2PChat() {
    if (_isMaster) {
        _p2pChatSock = -1; // Мастер ждет accept()
        _p2pListenSock = socket(AF_INET, SOCK_STREAM, 0);
        if (_p2pListenSock < 0) return;

        fcntl(_p2pListenSock, F_SETFL, O_NONBLOCK);
        int opt = 1; setsockopt(_p2pListenSock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
        sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_addr.s_addr = INADDR_ANY; addr.sin_port = htons(7779);
        if (bind(_p2pListenSock, (struct sockaddr*)&addr, sizeof(addr)) < 0) return;
        listen(_p2pListenSock, 1);
        std::cout << "[P2P] Master listening for chat on port 7779..." << std::endl;
    } else {
        _p2pChatSock = socket(AF_INET, SOCK_STREAM, 0);
        if (_p2pChatSock < 0) return;
        fcntl(_p2pChatSock, F_SETFL, O_NONBLOCK);
        sockaddr_in mAddr{}; mAddr.sin_family = AF_INET; mAddr.sin_addr.s_addr = inet_addr(NetworkManager::Get().GetOpponentIP().c_str()); mAddr.sin_port = htons(7779);
        std::cout << "[P2P] Guest connecting to " << NetworkManager::Get().GetOpponentIP() << std::endl;
        connect(_p2pChatSock, (struct sockaddr*)&mAddr, sizeof(mAddr));
    }
}

void NetworkGame::syncNetwork() {
    GameStatePacket myPacket;
    memset(&myPacket, 0, sizeof(GameStatePacket));

    myPacket.paddlePos = _paddle.GetPosition();
    if (_paddle.Has<RigidBodyComponent>()) {
        auto& bi = World::Get().GetPhysics().GetBodyInterface();
        JPH::Vec3 vel = bi.GetLinearVelocity(_paddle.Get<RigidBodyComponent>().bodyID);
        myPacket.paddleVel = {vel.GetX(), vel.GetY(), vel.GetZ()};
    }

    if (_isMaster) {
        myPacket.puckPos = _puck.GetPosition();
        if (_puck.Has<RigidBodyComponent>()) {
            auto& bi = World::Get().GetPhysics().GetBodyInterface();
            JPH::Vec3 v = bi.GetLinearVelocity(_puck.Get<RigidBodyComponent>().bodyID);
            myPacket.puckVel = {v.GetX(), v.GetY(), v.GetZ()};
        }
        myPacket.scorePlayer = _playerScore;
        myPacket.scoreOpponent = _opponentScore;
        myPacket.isPuckInPlay = _isPuckInPlay;
    }

    NetworkManager::Get().SendGameUpdate(myPacket);
    
    GameStatePacket opp = NetworkManager::Get().GetLastOpponentState();
    
    // ДИАГНОСТИЧЕСКИЙ ЛОГ (Раз в 60 кадров)
    static int logCounter = 0;
    if (++logCounter % 60 == 0) {
        std::cout << "[NetDiag] I am " << (_isMaster ? "MASTER" : "GUEST") 
                  << " | MyPos: " << myPacket.paddlePos.z 
                  << " | OppPos: " << opp.paddlePos.z 
                  << " | PuckInPlay: " << (_isMaster ? _isPuckInPlay : opp.isPuckInPlay)
                  << " | PuckPos: " << (_isMaster ? myPacket.puckPos.z : opp.puckPos.z) << std::endl;
    }

    // Если пакет пустой - игнорируем только часть про оппонента, но шайбу надо проверить
    bool hasOpponentData = simd_length(opp.paddlePos) > 0.001f;

    if (hasOpponentData) {
        // Применяем координаты оппонента
        _opponentPaddle.SetPosition(simd_lerp(_opponentPaddle.GetPosition(), opp.paddlePos, 0.3f));
        
        if (_opponentPaddle.Has<RigidBodyComponent>()) {
            auto& bi = World::Get().GetPhysics().GetBodyInterface();
            bi.SetPosition(_opponentPaddle.Get<RigidBodyComponent>().bodyID, 
                           JPH::RVec3(opp.paddlePos.x, opp.paddlePos.y, opp.paddlePos.z), 
                           JPH::EActivation::Activate);
            _opponentPaddle.SetLinearVelocity(opp.paddleVel);
        }
    }

    if (!_isMaster) {
        _isPuckInPlay = opp.isPuckInPlay;
        if (_isPuckInPlay) {
            // У гостя шайба Kinematic, обновляем её позицию и в ECS и в Physics
            simd_float3 targetPuckPos = opp.puckPos;
            _puck.SetPosition(simd_lerp(_puck.GetPosition(), targetPuckPos, 0.5f));
            
            if (_puck.Has<RigidBodyComponent>()) {
                auto& bi = World::Get().GetPhysics().GetBodyInterface();
                bi.SetPosition(_puck.Get<RigidBodyComponent>().bodyID, 
                               JPH::RVec3(_puck.GetPosition().x, _puck.GetPosition().y, _puck.GetPosition().z), 
                               JPH::EActivation::Activate);
                bi.SetLinearVelocity(_puck.Get<RigidBodyComponent>().bodyID, 
                                     JPH::Vec3(opp.puckVel.x, opp.puckVel.y, opp.puckVel.z));
            }
        } else {
            _puck.SetPosition({0, -5.0f, 0});
            if (_puck.Has<RigidBodyComponent>()) {
                auto& bi = World::Get().GetPhysics().GetBodyInterface();
                bi.SetPosition(_puck.Get<RigidBodyComponent>().bodyID, JPH::RVec3(0, -5.0f, 0), JPH::EActivation::DontActivate);
            }
        }
        
        // Синхронизация счета (Мастер всегда шлет истинный счет матча)
        _playerScore = opp.scorePlayer;
        _opponentScore = opp.scoreOpponent;
        
        // Сброс мыши, если гол
        if (!_isPuckInPlay && _puckTimer < 0.1f) {
            resetPuck(false);
        }
    }
}

void NetworkGame::OnDrawUI() {
    if (!_uiVisible) return;

    ImGui::SetNextWindowPos({10, 10}, ImGuiCond_Always);
    ImGui::Begin("Score", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);
    ImGui::SetWindowFontScale(2.5f);
    ImGui::TextColored({0, 1, 0, 1}, "YOU: %d", _playerScore);
    ImGui::TextColored({1, 0, 0, 1}, "OPP: %d", _opponentScore);
    ImGui::End();

    // UI для P2P Чата
    ImGui::SetNextWindowPos({10, (float)Application::Get().GetRenderer()->getLogicalSize().height - 200});
    ImGui::SetNextWindowSize({300, 180});
    ImGui::Begin("Direct Chat (P2P)");
    for (auto& msg : NetworkManager::Get().GetChatHistory()) ImGui::TextUnformatted(msg.c_str());
    
    if (ImGui::InputText("##chat", _chatInput, sizeof(_chatInput), ImGuiInputTextFlags_EnterReturnsTrue)) {
        if (_p2pChatSock != -1) send(_p2pChatSock, _chatInput, strlen(_chatInput), 0);
        _chatInput[0] = 0;
    }
    ImGui::End();
}

void NetworkGame::OnResize(float width, float height) {}
void NetworkGame::SetUIVisible(bool visible) { _uiVisible = visible; }
void NetworkGame::OnExit() { 
    _hasPreparedResources = false; 
    World::Get().GetPhysics().SetContactCallback(nullptr);
}

} // namespace Paloma