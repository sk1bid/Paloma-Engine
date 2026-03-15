//
//  Systems.hpp
//  Paloma Engine
//
//  Created by Artem on 07.02.2026.
//

#pragma once

#include "Components.hpp"
#include <entt.hpp>

#include "AAPLMathUtilities.h"

// Рекурсивно обновляет WorldTransformComponent для entity и всех его потомков
inline void updateWorldTransforms(entt::registry &registry,
                                  entt::entity entity) {
  if (entity == entt::null || !registry.valid(entity))
    return;

  auto *transform = registry.try_get<TransformComponent>(entity);
  auto *worldTransform = registry.try_get<WorldTransformComponent>(entity);
  auto *hierarchy = registry.try_get<HierarchyComponent>(entity);

  if (!worldTransform || !transform)
    return;

  // Если TRS изменились, пересобираем локальную матрицу
  if (transform->isDirty) {
      simd_float4x4 T = matrix4x4_translation(transform->position);
      simd_float4x4 R = simd_matrix4x4(transform->rotation);
      simd_float4x4 S = matrix4x4_scale(transform->scale);
      
      // Порядок: T * R * S
      transform->local = simd_mul(T, simd_mul(R, S));
      transform->isDirty = false;
  }

  // Вычисляем мировую матрицу
  if (hierarchy && hierarchy->parent != entt::null) {
    auto *parentWorld =
        registry.try_get<WorldTransformComponent>(hierarchy->parent);
    if (parentWorld) {
      worldTransform->world =
          matrix_multiply(parentWorld->world, transform->local);
    }
  } else {
    worldTransform->world = transform->local;
  }

  // Рекурсивно обновляем потомков
  if (hierarchy) {
    for (auto child : hierarchy->children) {
      if (registry.valid(child)) {
        updateWorldTransforms(registry, child);
      }
    }
  }}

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
void updateUniversalAnimationSystem(entt::registry& registry, float deltaTime);
