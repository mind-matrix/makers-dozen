#pragma once

#include <optional>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Creator/SteeredMotion.h"

namespace MakersDozen::Roaming {

/// The bodies of a physics world as the floor of a character.
class PhysicsFloor final : public Creator::FloorInterface {
public:
    /// `world` has to outlive this. Bodies that `filter` leaves out are no floor.
    explicit PhysicsFloor(const Junk::Physics::PhysicsWorld& world, const Junk::Physics::QueryFilter& filter = {});

    /// How far over the character's floor a place still counts, in metres: as much as it steps up while it walks, and
    /// more while it jumps over or climbs something.
    void setReach(float reach) noexcept;
    [[nodiscard]] float reach() const noexcept;
    void setFilter(const Junk::Physics::QueryFilter& filter) noexcept;

    /// The highest place straight under a point `reach` over `place`, or none where there is nothing far down.
    [[nodiscard]] std::optional<Creator::FloorSpot> find(const Junk::Core::Vec3& place, float reach) const;

    [[nodiscard]] Creator::FloorSpot under(const Junk::Core::Vec3& place) const override;

private:
    const Junk::Physics::PhysicsWorld& m_world;
    Junk::Physics::QueryFilter m_filter;
    float m_reach = 0.4f;
};

}  // namespace MakersDozen::Roaming
