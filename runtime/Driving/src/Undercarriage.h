#pragma once

#include <vector>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Water/BodyMotion.h"

namespace MakersDozen::Driving {

/// The legs that an aircraft stands on, with its wheels or its skids: each springs, rubs on the ground and brakes.
class Undercarriage final {
public:
    /// For an aircraft with the measures `frame` that weighs `mass` kilograms, with its centre of mass at `middle`.
    /// Its legs give by `sag` metres while it stands. It stands on nothing where it has neither wheels nor skids.
    Undercarriage(const Vehicles::VehicleFrame& frame, const Junk::Core::Vec3& middle, float mass, float sag);

    /// What the pilot does with it.
    struct Use {
        /// How far the front wheels turn to the left, in radians.
        float m_steer = 0.0f;
        /// From 0 to 1.
        float m_brake = 0.0f;
    };

    /// Has the ground on `layers` push `body` during the next step of `world`, which takes `seconds`. Returns how much
    /// of its weight it stands with, 0 in the air.
    float push(
        Junk::Physics::PhysicsWorld& world,
        Junk::Physics::BodyId body,
        const Water::BodyMotion& motion,
        const Use& use,
        Junk::Physics::LayerMask layers,
        float seconds) const;

private:
    struct Leg {
        /// Where it touches level ground while the aircraft stands.
        Junk::Core::Vec3 m_foot{};
        /// What it carries of the mass, in kilograms.
        float m_carries = 0.0f;
        bool m_steers = false;
        bool m_brakes = false;
        /// Whether it slides rather than rolls.
        bool m_isSkid = false;
    };

    std::vector<Leg> m_legs;
    float m_mass = 0.0f;
    float m_sag = 0.1f;
};

}  // namespace MakersDozen::Driving
