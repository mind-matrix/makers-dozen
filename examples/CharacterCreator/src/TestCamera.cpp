#include "TestCamera.h"

#include <algorithm>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::CharacterCreator {

namespace {

/// How much of the way from the character to the vehicle the camera goes in a second.
constexpr float GOES = 1.1f;

float eased(float share) noexcept {
    return share * share * (3.0f - 2.0f * share);
}

}  // namespace

Roaming::FollowCamera& TestCamera::onFoot() noexcept {
    return m_onFoot;
}

const Roaming::FollowCamera& TestCamera::onFoot() const noexcept {
    return m_onFoot;
}

Driving::ChaseCamera& TestCamera::riding() noexcept {
    return m_riding;
}

void TestCamera::ride(bool rides, bool atOnce) noexcept {
    m_rides = rides;
    m_share = atOnce ? (rides ? 1.0f : 0.0f) : m_share;
}

void TestCamera::advance(float seconds) noexcept {
    m_share = std::clamp(m_share + (m_rides ? GOES : -GOES) * seconds, 0.0f, 1.0f);
}

void TestCamera::orbit(float yaw, float pitch) noexcept {
    if (m_rides) {
        m_riding.orbit(yaw, pitch);
    } else {
        m_onFoot.orbit(yaw, pitch);
    }
}

void TestCamera::zoom(float factor) noexcept {
    if (m_rides) {
        m_riding.zoom(factor);
    } else {
        m_onFoot.zoom(factor);
    }
}

Junk::Core::Transform TestCamera::transform() const {
    const Junk::Core::Transform from = m_onFoot.transform();
    const Junk::Core::Transform to = m_riding.transform();
    const float share = eased(m_share);
    return {
        .translation = lerp(from.translation, to.translation, share),
        .rotation = slerp(from.rotation, to.rotation, share)};
}

Junk::Render::Camera TestCamera::lens() const {
    const Junk::Render::Camera from = m_onFoot.lens();
    const Junk::Render::Camera to = m_riding.lens();
    return {
        .verticalFovRadians =
            from.verticalFovRadians + (to.verticalFovRadians - from.verticalFovRadians) * eased(m_share),
        .nearZ = m_share >= 1.0f ? to.nearZ : from.nearZ,
        .farZ = std::max(from.farZ, to.farZ)};
}

}  // namespace MakersDozen::CharacterCreator
