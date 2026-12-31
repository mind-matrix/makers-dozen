#include "MakersDozen/Roaming/PhysicsFloor.h"

#include <optional>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Creator/SteeredMotion.h"

namespace MakersDozen::Roaming {

namespace {

using Creator::FloorSpot;
using Junk::Core::Vec3;
using Junk::Physics::RayHit;

/// How far under a place its floor is looked for, in metres.
constexpr float DEEPEST = 6.0f;
/// The least that a place faces upwards that one can stand on.
constexpr float LEVEL_ENOUGH = 0.6f;

}  // namespace

PhysicsFloor::PhysicsFloor(const Junk::Physics::PhysicsWorld& world, const Junk::Physics::QueryFilter& filter) :
        m_world(world), m_filter(filter) {
}

void PhysicsFloor::setReach(float reach) noexcept {
    m_reach = reach;
}

float PhysicsFloor::reach() const noexcept {
    return m_reach;
}

void PhysicsFloor::setFilter(const Junk::Physics::QueryFilter& filter) noexcept {
    m_filter = filter;
}

std::optional<FloorSpot> PhysicsFloor::find(const Vec3& place, float reach) const {
    const Vec3 from = place + Vec3{0.0f, reach, 0.0f};
    for (const RayHit& hit : m_world.castRayAll(from, {0.0f, -(reach + DEEPEST), 0.0f}, m_filter)) {
        if (hit.m_fraction > 0.0f && hit.m_normal.y > LEVEL_ENOUGH) {
            return FloorSpot{.m_height = hit.m_point.y, .m_normal = hit.m_normal};
        }
    }
    return std::nullopt;
}

FloorSpot PhysicsFloor::under(const Vec3& place) const {
    return find(place, m_reach).value_or(FloorSpot{.m_height = place.y});
}

}  // namespace MakersDozen::Roaming
