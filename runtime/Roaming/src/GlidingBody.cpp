#include "GlidingBody.h"

#include <algorithm>
#include <utility>

namespace MakersDozen::Roaming {

namespace {

using Junk::Core::Vec3;
using Junk::Physics::CharacterController;

/// The steepest that something may be, in radians, to be glided up instead of stopping the body.
constexpr float STEEPEST = 0.02f;
/// How far the body is lifted, in metres, by the edge of something that it would be pushed over rather than stopped by.
constexpr float LIFTED = 0.001f;

}  // namespace

std::unique_ptr<GlidingBody> GlidingBody::create(Junk::Physics::PhysicsWorld& world, const GlidingBodyDesc& desc) {
    std::unique_ptr<CharacterController> controller = CharacterController::create(
        world,
        {.m_position = desc.m_feet + Vec3{0.0f, desc.m_clears, 0.0f},
         .m_radius = desc.m_radius,
         .m_height = desc.m_height - desc.m_clears,
         .m_maxSlopeRadians = STEEPEST,
         .m_stepHeight = 0.0f,
         .m_stickDistance = 0.0f,
         .m_layer = desc.m_layer});
    return controller == nullptr ? nullptr : std::unique_ptr<GlidingBody>(new GlidingBody(std::move(controller), desc));
}

GlidingBody::GlidingBody(std::unique_ptr<CharacterController> controller, const GlidingBodyDesc& desc) :
        m_controller(std::move(controller)),
        m_feet(desc.m_feet),
        m_lift{0.0f, desc.m_clears, 0.0f},
        m_lowers(std::min(desc.m_radius, 0.9f * desc.m_clears)) {
}

const Vec3& GlidingBody::feet() const noexcept {
    return m_feet;
}

void GlidingBody::put(const Vec3& feet) {
    m_feet = feet;
    m_controller->setPosition(feet + m_lift);
}

const Vec3& GlidingBody::glide(const Vec3& velocity, float seconds) {
    const Vec3 level{velocity.x, 0.0f, velocity.z};
    const auto reachedFrom = [&](const Vec3& place) {
        m_controller->setPosition(place);
        m_controller->setVelocity(level);
        m_controller->update(seconds, {.m_velocity = level});
        return m_controller->position();
    };
    const Vec3 place = m_feet + m_lift;
    Vec3 reached = reachedFrom(place);
    if (reached.y > place.y + LIFTED) {
        reached = reachedFrom({place.x, place.y - m_lowers, place.z});
    }
    m_feet = {reached.x, m_feet.y, reached.z};
    return m_feet;
}

Junk::Physics::BodyId GlidingBody::body() const {
    return m_controller->body().value_or(Junk::Physics::BodyId{});
}

}  // namespace MakersDozen::Roaming
