#include "Clearance.h"

#include <algorithm>

namespace MakersDozen::Roaming {

namespace {

using Junk::Core::Quat;
using Junk::Core::Vec3;
using Junk::Physics::Shape;

/// The least half of the height between the round ends of the shape, in metres.
constexpr float SHORTEST = 0.05f;

float halfBetweenEnds(float radius, float height, float step) {
    return std::max(0.5f * (height - step) - radius, SHORTEST);
}

}  // namespace

Clearance::Clearance(const Junk::Physics::PhysicsWorld& world, float radius, float height, float step) :
        m_world(world),
        m_shape(Shape::capsule(halfBetweenEnds(radius, height, step), radius).value_or(Shape{})),
        m_middle(step + radius + halfBetweenEnds(radius, height, step)) {
}

void Clearance::setFilter(const Junk::Physics::QueryFilter& filter) noexcept {
    m_filter = filter;
}

bool Clearance::isAt(const Vec3& feet) const {
    return m_world.overlap(m_shape, feet + Vec3{0.0f, m_middle, 0.0f}, Quat{}, m_filter).empty();
}

bool Clearance::isBetween(const Vec3& from, const Vec3& to) const {
    return m_world.castShape(m_shape, from + Vec3{0.0f, m_middle, 0.0f}, Quat{}, to - from, m_filter).empty();
}

}  // namespace MakersDozen::Roaming
