#pragma once

#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Water/BodyMotion.h"

namespace MakersDozen::Driving {

/// The wings of an aircraft in the air that flows around them: they lift it until they stall.
class Wings final {
public:
    /// Those of `aircraft`, whose most lift with the flaps out is `mostLift` as `mostLiftOf` has it.
    Wings(const Vehicles::AircraftMeasures& aircraft, float mostLift);

    /// Which of them it still has.
    struct Still {
        bool m_left = true;
        bool m_right = true;
    };

    /// The most lift with the flaps out by `flaps`, from 0 to 1, against the pressure of the air and their area.
    [[nodiscard]] float mostWith(float flaps) const noexcept;

    /// The angle to the flow at which the lift is `coefficient`, in radians.
    [[nodiscard]] float angleFor(float coefficient, float flaps) const noexcept;

    /// Has the air press on them, and on the fuselage and the fin from the side, at `pressure` newtons a square metre.
    void push(
        Junk::Physics::PhysicsWorld& world,
        Junk::Physics::BodyId body,
        const Water::BodyMotion& motion,
        float pressure,
        float flaps,
        const Still& still) const;

    [[nodiscard]] float area() const noexcept;

private:
    [[nodiscard]] float levelWith(float flaps) const noexcept;

    /// In square metres.
    float m_area = 0.0f;
    /// How far the middle of one is from that of the aircraft.
    float m_aside = 0.0f;
    /// How fast their lift grows with the angle, the most that they have with the flaps in, how much more with them
    /// out, and how much that costs.
    float m_slope = 4.0f;
    float m_most = 1.4f;
    float m_flaps = 0.8f;
    float m_induced = 0.05f;
};

}  // namespace MakersDozen::Driving
