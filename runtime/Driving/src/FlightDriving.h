#pragma once

#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Driving {

/// What an aircraft flies like, beyond its `StyleDriving`.
struct FlightDriving {
    /// The top speed of the usual one in level flight, in kilometres an hour.
    float m_topSpeed = 250.0f;
    /// What its engines push it with at most at rest, or its rotor lifts, in newtons.
    float m_thrust = 1.0e4f;
    /// How much less they push at its top speed: that divides what they push at rest by 1 more than this.
    float m_fades = 2.0f;
    /// The slowest that the wings of the usual one still carry it with their flaps out, in metres a second.
    float m_slowest = 30.0f;
    /// How far its nose points above where it goes at most, how steeply it climbs and dives, and how far it banks, or
    /// how far a helicopter leans, in radians.
    float m_mostAngle = 0.25f;
    float m_climbs = 0.20f;
    float m_banks = 0.90f;
    /// The most and the least that its pilot asks of its wings, against its weight.
    float m_mostLoad = 2.5f;
    float m_leastLoad = 0.35f;
    /// How soon it points where its pilot wants, in one over seconds.
    float m_agility = 1.8f;
    /// How far its legs give while it stands on them, in metres.
    float m_sag = 0.15f;
    /// How quickly its engines follow the throttle, in one over seconds.
    float m_spooling = 1.0f;
    /// How fast its propeller or its rotor turns at full power, in radians a second.
    float m_turning = 120.0f;
};

[[nodiscard]] const FlightDriving& flightDrivingOf(Vehicles::BodyStyle style) noexcept;

/// What the engines of `recipe` push it with at `speed` metres a second with the throttle open, in newtons.
[[nodiscard]] float thrustAt(const Vehicles::VehicleRecipe& recipe, float speed);

/// The highest speed that the engines of `recipe` push it to in level flight, in metres a second.
[[nodiscard]] float flightSpeedOf(const Vehicles::VehicleRecipe& recipe);

/// How much the air holds an aircraft back that flies fast, for the square of its speed in metres a second.
[[nodiscard]] float flightDragOf(Vehicles::BodyStyle style);

/// The most lift of its wings with the flaps out, against the pressure of the air and their area, which has the usual
/// aircraft of its style fly as slowly as `FlightDriving::m_slowest`.
[[nodiscard]] float mostLiftOf(Vehicles::BodyStyle style);

}  // namespace MakersDozen::Driving
