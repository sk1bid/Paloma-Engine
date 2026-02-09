//
//  Systems.hpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#pragma once

#include "Components.hpp"
#include <entt.hpp>

// Рекурсивно обновляет WorldTransformComponent для entity и всех его потомков
inline void updateWorldTransforms(entt::registry &registry,
                                  entt::entity entity) {
  if (entity == entt::null)
    return;

  auto *transform = registry.try_get<TransformComponent>(entity);
  auto *worldTransform = registry.try_get<WorldTransformComponent>(entity);
  auto *hierarchy = registry.try_get<HierarchyComponent>(entity);

  if (!worldTransform)
    return;

  // Вычисляем мировую матрицу
  if (hierarchy && hierarchy->parent != entt::null) {
    auto *parentWorld =
        registry.try_get<WorldTransformComponent>(hierarchy->parent);
    if (parentWorld && transform) {
      worldTransform->world =
          matrix_multiply(parentWorld->world, transform->local);
    }
  } else if (transform) {
    worldTransform->world = transform->local;
  }

  // Рекурсивно обновляем потомков
  if (hierarchy) {
    for (auto child : hierarchy->children) {
      updateWorldTransforms(registry, child);
    }
  }
}

// Рекурсивно удаляет entity и всех его потомков
inline void destroyRecursive(entt::registry &registry, entt::entity entity) {
  if (entity == entt::null)
    return;

  auto *hierarchy = registry.try_get<HierarchyComponent>(entity);
  if (hierarchy) {
    for (auto child : hierarchy->children) {
      destroyRecursive(registry, child);
    }
  }

  registry.destroy(entity);
}

void updateAnimationSystem(entt::registry &registry, float deltaTime);
