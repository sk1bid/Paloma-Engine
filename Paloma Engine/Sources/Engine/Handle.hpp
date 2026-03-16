#pragma once
#include <cstdint>
#include <cstddef>
#include <functional>

namespace Paloma {

/**
 * @brief Легковесный типизированный идентификатор ресурса.
 * Размер 4 байта (uint32_t), что делает его идеальным для ECS компонентов.
 */
template <typename Tag>
struct Handle {
    uint32_t id = 0; // 0 — невалидный хендл

    bool IsValid() const { return id != 0; }
    
    bool operator==(const Handle& other) const { return id == other.id; }
    bool operator!=(const Handle& other) const { return id != other.id; }
    bool operator<(const Handle& other) const { return id < other.id; }
};

/**
 * @brief Оператор преобразования для удобства использования в хеш-таблицах (std::unordered_map)
 */
struct HandleHash {
    template <typename Tag>
    std::size_t operator()(const Handle<Tag>& h) const {
        return std::hash<uint32_t>{}(h.id);
    }
};

// Тэги для типов ресурсов
struct TextureTag {};
struct MeshTag {};
struct MaterialTag {};
struct SkeletonTag {};
struct AnimationTag {};
struct EnvironmentTag {};
struct ModelTag {};

// Основные типы хендлов для использования в движке
using TextureHandle     = Handle<TextureTag>;
using MeshHandle        = Handle<MeshTag>;
using MaterialHandle    = Handle<MaterialTag>;
using SkeletonHandle    = Handle<SkeletonTag>;
using AnimationHandle   = Handle<AnimationTag>;
using EnvironmentHandle = Handle<EnvironmentTag>;
using ModelHandle       = Handle<ModelTag>;

} // namespace Paloma
