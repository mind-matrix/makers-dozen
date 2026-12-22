#include "TurntableCamera.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "Junk/Core/Aabb.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/Camera.h"

namespace MakersDozen::CharacterCreator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Vec3;

constexpr float FRAMING_MARGIN = 1.08f;
constexpr float MIN_RADIUS = 1e-3f;
constexpr float NEAR_FRACTION_OF_RADIUS = 0.05f;
constexpr float FAR_MARGIN = 2.0f;
constexpr float TWO_PI = 2.0f * std::numbers::pi_v<float>;

Quat orientation(float yaw) {
    return Quat::fromAxisAngle(Vec3{0.0f, 1.0f, 0.0f}, yaw) *
           Quat::fromAxisAngle(Vec3{1.0f, 0.0f, 0.0f}, -TurntableCamera::PITCH_RADIANS);
}

}  // namespace

void TurntableCamera::frame(const Junk::Core::Aabb& bounds) {
    const Junk::Core::Aabb box = Junk::Core::isEmpty(bounds)
                                     ? Junk::Core::Aabb{.min = {-0.5f, -0.5f, -0.5f}, .max = {0.5f, 0.5f, 0.5f}}
                                     : bounds;
    m_centre = Junk::Core::center(box);
    m_radius = std::max(Junk::Core::length(Junk::Core::halfExtents(box)), MIN_RADIUS);
    m_yaw = 0.0f;
    m_zoom = 1.0f;
    m_pan = Vec3{};
}

void TurntableCamera::follow(const Junk::Core::Aabb& bounds, float seconds) {
    if (Junk::Core::isEmpty(bounds) || !(seconds > 0.0f)) {
        return;
    }
    const float radius = std::max(Junk::Core::length(Junk::Core::halfExtents(bounds)), MIN_RADIUS);
    const float timeConstant = radius > m_radius ? GROW_SECONDS : SETTLE_SECONDS;
    const float step = 1.0f - std::exp(-seconds / timeConstant);
    m_centre = m_centre + (Junk::Core::center(bounds) - m_centre) * step;
    m_radius += (radius - m_radius) * step;
}

void TurntableCamera::setView(float aspect, const ViewArea& area) {
    m_aspect = aspect > 0.0f ? aspect : 1.0f;
    m_area.m_centre = area.m_centre;
    m_area.m_size.x = area.m_size.x > 0.0f ? area.m_size.x : 1.0f;
    m_area.m_size.y = area.m_size.y > 0.0f ? area.m_size.y : 1.0f;
}

void TurntableCamera::turn(float radians) {
    m_yaw = std::remainder(m_yaw + radians, TWO_PI);
}

void TurntableCamera::zoom(float factor) {
    if (!(factor > 0.0f)) {
        return;
    }
    m_zoom = std::clamp(m_zoom * factor, MIN_ZOOM, MAX_ZOOM);
}

void TurntableCamera::zoomAt(float factor, const Junk::Core::Vec2& at) {
    const float before = distance();
    zoom(factor);
    const float tangent = std::tan(FIELD_OF_VIEW_RADIANS / 2.0f);
    const float slide = (before - distance()) * tangent;
    const Quat rotation = orientation(m_yaw);
    const Vec3 right = Junk::Core::rotate(rotation, Vec3{1.0f, 0.0f, 0.0f});
    const Vec3 up = Junk::Core::rotate(rotation, Vec3{0.0f, 1.0f, 0.0f});
    movePan(right * ((at.x - m_area.m_centre.x) * m_aspect * slide) + up * ((at.y - m_area.m_centre.y) * slide));
}

void TurntableCamera::pan(const Junk::Core::Vec2& drag) {
    const float pictureHeight = 2.0f * distance() * std::tan(FIELD_OF_VIEW_RADIANS / 2.0f);
    const Quat rotation = orientation(m_yaw);
    const Vec3 right = Junk::Core::rotate(rotation, Vec3{1.0f, 0.0f, 0.0f});
    const Vec3 up = Junk::Core::rotate(rotation, Vec3{0.0f, 1.0f, 0.0f});
    movePan((right * drag.x + up * drag.y) * -pictureHeight);
}

void TurntableCamera::resetFocus() {
    m_pan = Vec3{};
    m_zoom = 1.0f;
}

void TurntableCamera::movePan(const Junk::Core::Vec3& by) {
    m_pan = m_pan + by;
    const float length = Junk::Core::length(m_pan);
    if (length > m_radius) {
        m_pan = m_pan * (m_radius / length);
    }
}

float TurntableCamera::distance() const noexcept {
    const float tangent = std::tan(FIELD_OF_VIEW_RADIANS / 2.0f);
    const float fitHeight = m_radius / (tangent * m_area.m_size.y);
    const float fitWidth = m_radius / (tangent * m_aspect * m_area.m_size.x);
    return std::max(fitHeight, fitWidth) * FRAMING_MARGIN * m_zoom;
}

float TurntableCamera::yaw() const noexcept {
    return m_yaw;
}

Junk::Core::Transform TurntableCamera::transform() const {
    const Quat rotation = orientation(m_yaw);
    const float depth = distance();
    const float tangent = std::tan(FIELD_OF_VIEW_RADIANS / 2.0f);
    const Vec3 right = Junk::Core::rotate(rotation, Vec3{1.0f, 0.0f, 0.0f});
    const Vec3 up = Junk::Core::rotate(rotation, Vec3{0.0f, 1.0f, 0.0f});
    const Vec3 back = Junk::Core::rotate(rotation, Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 shift =
        right * (m_area.m_centre.x * depth * tangent * m_aspect) + up * (m_area.m_centre.y * depth * tangent);
    return Junk::Core::Transform{.translation = m_centre + m_pan - shift + back * depth, .rotation = rotation};
}

Junk::Render::Camera TurntableCamera::camera() const {
    const float depth = distance();
    return Junk::Render::Camera{
        .verticalFovRadians = FIELD_OF_VIEW_RADIANS,
        .nearZ = std::max((depth - m_radius) * 0.5f, m_radius * NEAR_FRACTION_OF_RADIUS),
        .farZ = (depth + m_radius) * FAR_MARGIN};
}

}  // namespace MakersDozen::CharacterCreator
