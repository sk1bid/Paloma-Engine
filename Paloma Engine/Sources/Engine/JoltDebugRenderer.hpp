#pragma once

#ifndef JPH_DEBUG_RENDERER
#define JPH_DEBUG_RENDERER
#endif

#include <Jolt/Jolt.h>
#include <Jolt/Renderer/DebugRendererSimple.h>
#include "Debug.hpp"
#include <string_view>

namespace Paloma {

/**
 * @brief Адаптер для встроенного дебаг-рендерера Jolt.
 * Перенаправляет запросы Jolt на отрисовку в нашу систему Paloma::Debug.
 * Наследуется от DebugRendererSimple, чтобы автоматически обрабатывать сложные формы через DrawTriangle/DrawLine.
 */
class JoltDebugRendererImpl final : public JPH::DebugRendererSimple {
public:
    JoltDebugRendererImpl() {
        // Базовый класс JPH::DebugRenderer сам вызывает Initialize() и устанавливает sInstance.
        // Повторный вызов здесь приводит к ассерту.
    }

    // Рисование линии — основной примитив для Jolt
    virtual void DrawLine(JPH::RVec3Arg inFrom, JPH::RVec3Arg inTo, JPH::ColorArg inColor) override {
        simd_float3 from = { inFrom.GetX(), inFrom.GetY(), inFrom.GetZ() };
        simd_float3 to = { inTo.GetX(), inTo.GetY(), inTo.GetZ() };
        simd_float4 color = { inColor.r / 255.0f, inColor.g / 255.0f, inColor.b / 255.0f, inColor.a / 255.0f };
        Paloma::Debug::DrawLine(from, to, color);
    }

    // Jolt требует реализации этого метода
    virtual void DrawText3D(JPH::RVec3Arg inPos, const std::string_view &inText, JPH::ColorArg inColor = JPH::Color::sWhite, float inHeight = 0.5f) override {
        // Пока не поддерживаем текст в 3D
    }
};

} // namespace Paloma