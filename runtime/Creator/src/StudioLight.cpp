#include "MakersDozen/Creator/StudioLight.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

/// A lamp behind a square of white cloth.
struct Softbox {
    Vec3 m_towards{};
    /// Half its width and height, as tangents seen from the subject.
    float m_halfWidth = 0.5f;
    float m_halfHeight = 0.5f;
    Vec3 m_light{};
};

const std::array<Softbox, 5>& softboxes() {
    static const std::array<Softbox, 5> BOXES{{
        {normalize(Vec3{-0.62f, 0.62f, 0.72f}), 0.42f, 0.52f, Vec3{12.5f, 11.8f, 10.9f}},
        {normalize(Vec3{0.95f, 0.12f, 0.55f}), 0.50f, 0.85f, Vec3{1.55f, 1.70f, 1.95f}},
        {normalize(Vec3{-0.85f, 0.30f, -0.85f}), 0.16f, 0.95f, Vec3{6.2f, 6.8f, 7.8f}},
        {normalize(Vec3{0.90f, 0.35f, -0.75f}), 0.16f, 0.95f, Vec3{8.8f, 7.9f, 6.8f}},
        {normalize(Vec3{0.05f, 1.0f, -0.10f}), 0.70f, 0.45f, Vec3{2.2f, 2.2f, 2.2f}},
    }};
    return BOXES;
}

float edge(float distance, float softness) {
    const float t = std::clamp(0.5f - distance / softness, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

Vec3 studioRadiance(const Vec3& direction) {
    const float up = direction.y * 0.5f + 0.5f;
    Vec3 light = Vec3{0.115f, 0.112f, 0.115f} * (1.0f - up) + Vec3{0.200f, 0.208f, 0.225f} * up;
    for (const Softbox& box : softboxes()) {
        const float ahead = dot(direction, box.m_towards);
        if (ahead <= 0.05f) {
            continue;
        }
        const Vec3 across = normalize(cross(Vec3{0.0f, 1.0f, 0.02f}, box.m_towards));
        const Vec3 upwards = cross(box.m_towards, across);
        const float x = std::abs(dot(direction, across) / ahead) - box.m_halfWidth;
        const float y = std::abs(dot(direction, upwards) / ahead) - box.m_halfHeight;
        const float glow = 0.72f + 0.28f * std::clamp(-std::max(x, y) / box.m_halfWidth, 0.0f, 1.0f);
        light = light + box.m_light * (edge(x, 0.10f) * edge(y, 0.10f) * glow);
    }
    return light;
}

StudioLight::StudioLight(std::unique_ptr<Lighting::BakedLight> light) : m_light(std::move(light)) {
}

std::unique_ptr<StudioLight> StudioLight::create(Junk::Rhi::RenderDeviceInterface& device) {
    std::unique_ptr<Lighting::BakedLight> light = Lighting::BakedLight::create(device, "creatorStudio", studioRadiance);
    return light == nullptr ? nullptr : std::unique_ptr<StudioLight>(new StudioLight(std::move(light)));
}

const Junk::Render::Environment& StudioLight::environment() const noexcept {
    return m_light->environment();
}

}  // namespace MakersDozen::Creator
