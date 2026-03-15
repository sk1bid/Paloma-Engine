//
//  Systems.cpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#include "Systems.hpp"
#include "AAPLMathUtilities.h"
#include <algorithm>

// Обновляет скелетную анимацию (ozz-animation)
void updateAnimationSystem(entt::registry &registry, float deltaTime) {
    auto view = registry.view<AnimatorComponent>();
    for (auto entity : view) {
        auto &animator = view.get<AnimatorComponent>(entity);
        animator.player.update(deltaTime);
    }
}

// Поиск нужного кадра (keyframe) в массиве временных меток
static int findKeyframeIndex(const std::vector<float>& timestamps, float time) {
    if (timestamps.empty()) return -1;
    auto it = std::lower_bound(timestamps.begin(), timestamps.end(), time);
    if (it == timestamps.begin()) return 0;
    return (int)std::distance(timestamps.begin(), it) - 1;
}

// Универсальная система анимации нод (движение камер, мешей, света)
void updateUniversalAnimationSystem(entt::registry& registry, float deltaTime) {
    if (!registry.ctx().contains<SceneResourceContext>()) return;
    auto& ctx = registry.ctx().get<SceneResourceContext>();
    
    auto playerView = registry.view<AnimationPlayerComponent>();
    for (auto playerEntity : playerView) {
        auto& player = playerView.get<AnimationPlayerComponent>(playerEntity);
        if (!player.isPlaying || player.animationIndex >= ctx.animations.size()) {
            continue;
        }
        
        const auto& anim = ctx.animations[player.animationIndex];
        player.currentTime += deltaTime * player.speed;
        
        // Зацикливание или остановка в конце
        if (player.loop) {
            player.currentTime = fmod(player.currentTime, anim.duration);
        } else {
            player.currentTime = std::min(player.currentTime, anim.duration);
        }
        
        // Применяем изменения ко всем каналам текущего клипа
        for (const auto& channel : anim.channels) {
            if (channel.targetEntity == entt::null || channel.samplerIndex < 0 || (size_t)channel.samplerIndex >= anim.samplers.size()) {
                continue;
            }
            
            const auto& sampler = anim.samplers[channel.samplerIndex];
            if (sampler.inputTimes.size() < 2 || sampler.outputValues.size() < sampler.inputTimes.size()) continue;
            
            int idx0 = findKeyframeIndex(sampler.inputTimes, player.currentTime);
            int idx1 = std::min(idx0 + 1, (int)sampler.inputTimes.size() - 1);
            if (idx0 < 0 || (size_t)idx1 >= sampler.outputValues.size()) continue;
            
            float t0 = sampler.inputTimes[idx0];
            float t1 = sampler.inputTimes[idx1];
            float factor = (idx0 == idx1) ? 0.0f : (player.currentTime - t0) / (t1 - t0);
            
            auto* transform = registry.try_get<TransformComponent>(channel.targetEntity);
            if (!transform) continue;
            
            switch (channel.targetPath) {
                case AnimationPath::Translation: {
                    simd_float3 v0 = simd_make_float3(sampler.outputValues[idx0]);
                    simd_float3 v1 = simd_make_float3(sampler.outputValues[idx1]);
                    transform->position = vector_lerp(v0, v1, factor);
                    transform->isDirty = true;
                    break;
                }
                case AnimationPath::Rotation: {
                    simd_float4 q0 = sampler.outputValues[idx0];
                    simd_float4 q1 = sampler.outputValues[idx1];
                    transform->rotation = simd_quaternion(quaternion_slerp(q0, q1, factor));
                    transform->isDirty = true;
                    break;
                }
                case AnimationPath::Scale: {
                    simd_float3 s0 = simd_make_float3(sampler.outputValues[idx0]);
                    simd_float3 s1 = simd_make_float3(sampler.outputValues[idx1]);
                    transform->scale = vector_lerp(s0, s1, factor);
                    transform->isDirty = true;
                    break;
                }
                default:
                    break;
            }
        }
    }
}