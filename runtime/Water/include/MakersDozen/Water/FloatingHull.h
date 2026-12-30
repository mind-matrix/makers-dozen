#pragma once

#include <vector>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Water/Lake.h"

namespace MakersDozen::Water {

/// A piece of a hull: an upright column from its bottom to its upper edge, in the space of its body.
struct HullColumn {
    /// The middle of the piece of the bottom.
    Junk::Core::Vec3 m_foot{};
    /// The way that the bottom faces there, of length 1.
    Junk::Core::Vec3 m_normal{0.0f, -1.0f, 0.0f};
    /// How large the column is seen from above, in square metres.
    float m_area = 0.1f;
    float m_height = 0.3f;
};

/// How water resists a hull.
struct HullNature {
    /// How much of the push of the water that the bottom runs into counts: what lifts a fast hull out of the water.
    float m_lift = 0.7f;
    /// How much the water rubs along the hull.
    float m_friction = 0.005f;
    /// How soon it stops bobbing, in newtons for each square metre and metre a second.
    float m_calming = 650.0f;
    /// The most that its own waves hold it back, against its weight, and the speed in metres a second at which they do:
    /// a slower hull makes smaller waves, and a faster one leaves them behind.
    float m_waves = 0.10f;
    float m_waveSpeed = 2.5f;
};

/// What the water does to a hull at the moment.
struct Floating {
    /// How much of the hull is under water, from 0 to 1.
    float m_share = 0.0f;
    /// How much water it presses away, in cubic metres.
    float m_volume = 0.0f;
};

/// A hull that floats on a lake: it bobs in the waves, rights itself or tips over as its shape has it, and rises out of
/// the water when it is fast.
class FloatingHull final {
public:
    FloatingHull(std::vector<HullColumn> columns, const HullNature& nature);

    /// Has `lake` act on `body` during the next step of `world`.
    Floating push(Junk::Physics::PhysicsWorld& world, Junk::Physics::BodyId body, const Lake& lake) const;

    /// Leaves in `lake` what the hull does to the water in `seconds`: waves where it runs into the water, and foam that
    /// grows with its speed. A fast hull also throws up spray along its sides.
    void stir(const Junk::Physics::PhysicsWorld& world, Junk::Physics::BodyId body, Lake& lake, float seconds) const;

    [[nodiscard]] const std::vector<HullColumn>& columns() const noexcept;

    /// How deep the hull sinks into still water when it is level and weighs `mass` kilograms: the height of the still
    /// surface in its space. The upper edge of its highest column when it cannot carry that.
    [[nodiscard]] float waterlineFor(float mass) const;

private:
    std::vector<HullColumn> m_columns;
    /// How far the side of the hull is from the middle at each of the columns.
    std::vector<float> m_sides;
    HullNature m_nature{};
};

}  // namespace MakersDozen::Water
