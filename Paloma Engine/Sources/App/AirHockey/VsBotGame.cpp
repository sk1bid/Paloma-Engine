#include "VsBotGame.hpp"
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

void VsBotGame::OnEnter() {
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

    // Включаем экран загрузки
    pRenderer->setResourcesReady(false);
    pRenderer->setLoadingProgress(0.0f);

    World::Get().SetEnvironment(getPath("kloppenheim_06_4k", "hdr"), 1.0f, [this, pRenderer]() {
        _hasPreparedResources = true;
        pRenderer->setResourcesReady(true);
        pRenderer->setLoadingProgress(1.0f);
        resetPuck(false);
    });

    buildArena();

    // Регистрация контактов (для вибрации и звуков)
    World::Get().GetPhysics().SetContactCallback([this](entt::entity e1, entt::entity e2) {
        bool isPuck = (e1 == (entt::entity)_puck || e2 == (entt::entity)_puck);
        bool isPaddle = (e1 == (entt::entity)_paddle || e2 == (entt::entity)_paddle);
        
        if (isPuck && isPaddle) {
            Input::TriggerHapticFeedback();
        }
    });

    _camera.position = {0, 12.4f, 17.5f};
    _camera.fieldOfViewDegrees = 60.0f;
    _camera.nearZ = 0.1f;
    _camera.farZ = 100.0f;
    _cameraTarget = {0, 0, 0};
}

void VsBotGame::buildArena() {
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
        .SetMaterial(puckMat)
        .AddPhysicsCylinder(0.4f, 0.2f, JPH::EMotionType::Dynamic, _puckRestitution, 0.0f)
        .SetAllowedDOFs(true, false, true, false, false, false)
        .SetMotionQuality(true);

    // БИТЫ
    _paddle = World::Get().SpawnCylinder({0, 0.2f, 7.5f}, 0.6f, 0.6f, 0.4f, 32, "Paddle")
        .SetMaterial(paddleMat)
        .AddPhysicsCylinder(0.6f, 1.0f, JPH::EMotionType::Kinematic, _paddleRestitution, 0.0f) 
        .SetAllowedDOFs(true, false, true, false, false, false)
        .SetMotionQuality(true);

    _opponentPaddle = World::Get().SpawnCylinder({0, 0.2f, -7.5f}, 0.6f, 0.6f, 0.4f, 32, "OpponentPaddle")
        .SetMaterial(opponentMat)
        .AddPhysicsCylinder(0.6f, 1.0f, JPH::EMotionType::Kinematic, _paddleRestitution, 0.0f) 
        .SetAllowedDOFs(true, false, true, false, false, false)
        .SetMotionQuality(true);
}

void VsBotGame::resetPuck(bool playerScored) {
    _isPuckInPlay = true;
    _puckTimer = 0.0f;
    _stuckTimer = 0.0f;
    
    auto& bi = World::Get().GetPhysics().GetBodyInterface();

    // Останавливаем и центрируем биты
    simd_float3 playerStartPos = {0, 0.2f, 7.5f};
    simd_float3 opponentStartPos = {0, 0.2f, -7.5f};

    _paddle.SetPosition(playerStartPos);
    _paddle.SetLinearVelocity({0, 0, 0});
    if (_paddle.Has<RigidBodyComponent>()) {
        bi.SetPosition(_paddle.Get<RigidBodyComponent>().bodyID, JPH::RVec3(playerStartPos.x, playerStartPos.y, playerStartPos.z), JPH::EActivation::Activate);
        bi.SetLinearVelocity(_paddle.Get<RigidBodyComponent>().bodyID, JPH::Vec3::sZero());
    }

    _opponentPaddle.SetPosition(opponentStartPos);
    _opponentPaddle.SetLinearVelocity({0, 0, 0});
    if (_opponentPaddle.Has<RigidBodyComponent>()) {
        bi.SetPosition(_opponentPaddle.Get<RigidBodyComponent>().bodyID, JPH::RVec3(opponentStartPos.x, opponentStartPos.y, opponentStartPos.z), JPH::EActivation::Activate);
        bi.SetLinearVelocity(_opponentPaddle.Get<RigidBodyComponent>().bodyID, JPH::Vec3::sZero());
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
    _puck.SetPosition(spawnPos);
    
    if (_puck.Has<RigidBodyComponent>()) {
        auto& rb = _puck.Get<RigidBodyComponent>();
        
        // Убираем пинок: шайба теперь стоит неподвижно при спавне
        bi.SetLinearAndAngularVelocity(rb.bodyID, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        bi.SetPosition(rb.bodyID, JPH::RVec3(spawnPos.x, 0.1f, spawnPos.z), JPH::EActivation::Activate);
        bi.ActivateBody(rb.bodyID);
    }
}

void VsBotGame::OnUpdate(float deltaTime) {
    if (!_hasPreparedResources) return;

    Timer logicTimer;

    if (_isPuckInPlay) {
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
        }

        // Гол игрока (шайба за улетела за ворота ИИ)
        if (puckPos.z < -10.4f) {
            _playerScore++;
            _isPuckInPlay = false;
            _puckTimer = 0.0f;
            _lastGoalByPlayer = true;
            
            // Убираем шайбу "под стол", чтобы она исчезла
            _puck.SetPosition({0, -5.0f, 0});
            if (_puck.Has<RigidBodyComponent>()) {
                World::Get().GetPhysics().GetBodyInterface().SetPosition(_puck.Get<RigidBodyComponent>().bodyID, JPH::RVec3(0, -5.0f, 0), JPH::EActivation::DontActivate);
                World::Get().GetPhysics().GetBodyInterface().SetLinearAndAngularVelocity(_puck.Get<RigidBodyComponent>().bodyID, JPH::Vec3::sZero(), JPH::Vec3::sZero());
            }
        } 
        // Гол ИИ (шайба улетела за ворота игрока)
        else if (puckPos.z > 10.4f) {
            _opponentScore++;
            _isPuckInPlay = false;
            _puckTimer = 0.0f;
            _lastGoalByPlayer = false;
            
            _puck.SetPosition({0, -5.0f, 0});
            if (_puck.Has<RigidBodyComponent>()) {
                World::Get().GetPhysics().GetBodyInterface().SetPosition(_puck.Get<RigidBodyComponent>().bodyID, JPH::RVec3(0, -5.0f, 0), JPH::EActivation::DontActivate);
                World::Get().GetPhysics().GetBodyInterface().SetLinearAndAngularVelocity(_puck.Get<RigidBodyComponent>().bodyID, JPH::Vec3::sZero(), JPH::Vec3::sZero());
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

    if (_isBotVsBot) {
        updateAI(_paddle, _bottomBotState, _bottomBotParams, deltaTime, false);
    } else {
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
                    targetPos.z = std::clamp(targetPos.z, 0.62f, 9.38f);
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
    }

    updateAI(_opponentPaddle, _botState, _botParams, deltaTime, true);

    _logicTime = (float)logicTimer.elapsedMs();

    Timer physTimer;
    World::Get().Update(deltaTime);
    _physicsTime = (float)physTimer.elapsedMs();

    if (_isBotVsBot && !_uiVisible) {
        // Вращаем камеру вокруг стола в меню
        static float camAngle = 0.0f;
        camAngle += deltaTime * 0.2f;
        _camera.position = {sin(camAngle) * 17.5f, 12.4f, cos(camAngle) * 17.5f};
    } else {
        // Стандартная позиция камеры для игрока
        _camera.position = {0, 12.4f, 17.5f};
    }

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

void VsBotGame::ResetMatch() {
    _playerScore = 0;
    _opponentScore = 0;
    resetPuck(true);
}

void VsBotGame::updateAI(Paloma::Entity& paddle, AIState& state, const AIParams& params, float deltaTime, bool isTopBot) {
    if (!_isPuckInPlay) {
        paddle.SetLinearVelocity({0, 0, 0});
        return;
    }

    auto puckPos = _puck.GetPosition();
    auto myPos = paddle.GetPosition();
    auto& pRb = _puck.Get<RigidBodyComponent>();
    auto& bi = World::Get().GetPhysics().GetBodyInterface();
    JPH::Vec3 pVel = bi.GetLinearVelocity(pRb.bodyID);
    
    float sideMultiplier = isTopBot ? -1.0f : 1.0f;
    
    // Считаем своей половиной все вплоть до -1.5 метра за экватор (чтобы атаковать центр)
    bool isPuckOnMySide = (puckPos.z * sideMultiplier > -1.5f);
    bool isPuckBehindMe = (puckPos.z * sideMultiplier > myPos.z * sideMultiplier);
    
    // Анти-застревание: если шайба почти не движется по оси Z
    bool isPuckStuck = (std::abs(pVel.GetZ()) < 0.5f);
    
    // Генерация ошибки (раз в секунду, чтобы плавно к ней ехать)
    state.timeSinceLastDecision += deltaTime;
    if (state.timeSinceLastDecision > 1.0f) {
        state.timeSinceLastDecision = 0.0f;
        state.currentError = ((float)rand() / RAND_MAX - 0.5f) * params.errorMargin;
    }

    float targetX = 0.0f;
    float targetZ = params.defenseZ;

    if (isPuckBehindMe && isPuckOnMySide) {
        targetZ = isTopBot ? -9.5f : 9.5f; 
        targetX = puckPos.x > 0.0f ? puckPos.x - 1.5f : puckPos.x + 1.5f; 
    } 
    else if (isPuckOnMySide || isPuckStuck) {
        bool isPuckApproaching = (pVel.GetZ() * sideMultiplier > 0.1f);

        if (isPuckApproaching && !isPuckStuck) {
            float timeToImpact = std::abs((puckPos.z - myPos.z) / (pVel.GetZ() + 0.0001f));
            float predictedX = puckPos.x + pVel.GetX() * timeToImpact;

            targetX = std::clamp(predictedX + state.currentError, -4.0f, 4.0f);
            targetZ = params.defenseZ;
        } else {
            float distanceToPuckZ = std::abs(puckPos.z - myPos.z);

            if (distanceToPuckZ > 1.5f) {
                // ФАЗА 1: ПОДГОТОВКА (Едем к шайбе, но не черепахой)
                targetX = puckPos.x;
                targetZ = puckPos.z - (1.0f * sideMultiplier);
            } else {
                // ФАЗА 2: УДАР (Резкий выпад с прицеливанием)
                float goalTargetX = 0.0f;
                float diffX = puckPos.x - goalTargetX;
                targetX = puckPos.x + (diffX * 0.4f) + state.currentError;
                targetZ = params.attackZ;
            }
        }
    } else {
        targetX = puckPos.x * 0.5f; 
        targetZ = params.defenseZ;
    }

    // Ограничиваем зону движения биты (30% от своей половины поля)
    simd_float3 finalTarget = {targetX, 0.2f, targetZ};
    finalTarget.x = std::clamp(finalTarget.x, -4.3f, 4.3f);
    
    if (isTopBot) {
        // Половина поля: от -9.4 до 0. 30% от 9.4 = ~2.8. Итоговая граница: -6.6
        finalTarget.z = std::clamp(finalTarget.z, -9.4f, -6.6f);
    } else {
        // Половина поля: от 0 до 9.4. Граница: 6.6
        finalTarget.z = std::clamp(finalTarget.z, 6.6f, 9.4f);
    }

    // Плавное движение к цели (П-регулятор каждый кадр = нет рывков)
    if (deltaTime > 0.0001f) {
        simd_float3 diff = finalTarget - myPos;
        float distance = simd_length(diff);
        
        if (distance > 0.01f) {
            simd_float3 direction = diff / distance;
            
            // Плавный расчет скорости: используем П-регулятор, но с ограничением
            float distanceToPuckZ = std::abs(puckPos.z - myPos.z);
            bool isAttacking = (targetZ == params.attackZ);
            
            // Коэффициент усиления (Gain): в атаке он выше
            float gain = isAttacking ? params.acceleration * 4.0f : params.acceleration;
            if (isPuckBehindMe) gain *= 2.0f;

            // Расчитываем желаемую скорость на основе дистанции
            float desiredSpeed = distance * gain;
            
            // Ограничиваем физическими пределами бота
            desiredSpeed = std::min(desiredSpeed, params.maxSpeed);
            
            // ЗАЩИТА ОТ ТРЯСКИ: Скорость не должна позволять пролететь цель за один кадр
            float maxSafeSpeed = distance / (deltaTime + 0.0001f);
            desiredSpeed = std::min(desiredSpeed, maxSafeSpeed);
            
            simd_float3 velocity = direction * desiredSpeed;
            
            paddle.SetLinearVelocity(velocity);
        } else {
            paddle.SetLinearVelocity({0, 0, 0});
        }
    }
}

void VsBotGame::OnDrawUI() {
    if (!_uiVisible) return;

    ImGui::SetNextWindowPos({10, 10}, ImGuiCond_Always);
    ImGui::Begin("Score", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);
    ImGui::SetWindowFontScale(2.5f);
    ImGui::TextColored({0, 1, 0, 1}, "P: %d", _playerScore);
    ImGui::TextColored({1, 0, 0, 1}, "O: %d", _opponentScore);
    ImGui::End();

    ImGui::Begin("Air Hockey Settings");
    if (ImGui::Button("Reset Game")) { _playerScore = 0; _opponentScore = 0; resetPuck(true); }
    ImGui::SameLine();
    if (ImGui::Button(Input::IsMouseCaptured() ? "Release Mouse (Esc)" : "Capture Mouse")) Input::SetMouseCaptured(!Input::IsMouseCaptured());
    
    if (ImGui::CollapsingHeader("Profiling")) {
        ImGui::Text("Logic:   %.3f ms", _logicTime);
        ImGui::Text("Physics: %.3f ms", _physicsTime);
        ImGui::Text("Render:  %.3f ms", _renderTime);
        ImGui::Text("FPS:     %.1f", ImGui::GetIO().Framerate);
    }

    if (ImGui::CollapsingHeader("AI & Gameplay", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("AI Max Speed", &_botParams.maxSpeed, 5.0f, 50.0f);
        ImGui::SliderFloat("AI Accel", &_botParams.acceleration, 1.0f, 20.0f);
        ImGui::SliderFloat("Max Puck Speed", &_maxPuckSpeed, 5.0f, 50.0f);
        
        bool physDebug = World::Get().IsPhysicsDebugEnabled();
        if (ImGui::Checkbox("Physics Debug", &physDebug)) {
            World::Get().SetPhysicsDebug(physDebug);
        }
    }

    if (ImGui::CollapsingHeader("Physics Materials")) {
        ImGui::SliderFloat("Puck Bounciness", &_puckRestitution, 0.0f, 2.0f);
        ImGui::SliderFloat("Paddle Bounciness", &_paddleRestitution, 0.0f, 2.0f);
        ImGui::SliderFloat("Border Bounciness", &_borderRestitution, 0.0f, 2.0f);
        ImGui::SliderFloat("Table Friction", &_tableFriction, 0.0f, 0.1f);
    }

    if (ImGui::CollapsingHeader("Camera")) {
        ImGui::DragFloat3("Pos", (float*)&_camera.position, 0.1f);
        ImGui::DragFloat3("Target", (float*)&_cameraTarget, 0.1f);
    }
    
    ImGui::End();
}

void VsBotGame::OnResize(float width, float height) {}
void VsBotGame::OnExit() { 
    _hasPreparedResources = false; 
    World::Get().GetPhysics().SetContactCallback(nullptr);
}

} // namespace Paloma