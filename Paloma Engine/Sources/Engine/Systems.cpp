//
//  Systems.cpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#include "Systems.hpp"

void updateAnimationSystem(entt::registry &registry, float deltaTime) {
  auto view = registry.view<AnimatorComponent>();
  for (auto entity : view) {
    auto &animator = view.get<AnimatorComponent>(entity);
    animator.player.update(deltaTime);
  }
}