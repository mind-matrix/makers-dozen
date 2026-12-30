#pragma once

#include <array>

#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Driving {

/// What a body style drives like.
struct StyleDriving {
    /// In kilograms, with the rider of a cycle; those of boats and aircraft follow from their measures.
    float m_mass = 1500.0f;
    float m_torque = 300.0f;
    /// What its engine gives at most, or the arms of the crew of a boat without one, in kilowatts.
    float m_power = 110.0f;
    /// The speed that its engine is limited to, in kilometres an hour, and the fastest that it goes backwards. An
    /// aircraft never flies faster by its engines.
    float m_limiter = 250.0f;
    float m_backwards = 1000.0f;
    float m_idleRpm = 900.0f;
    float m_maxRpm = 6400.0f;
    std::array<float, 6> m_gears{3.60f, 2.19f, 1.41f, 1.00f, 0.76f, 0.60f};
    float m_reverseGear = -3.40f;
    /// How long a change of gear takes, in seconds.
    float m_shiftSeconds = 0.8f;
    float m_differential = 3.7f;
    /// How well the air flows around it: the drag coefficient.
    float m_drag = 0.30f;
    /// How much its engine resists being revved up, in kg m^2 for each newton metre that it gives, and how much faster
    /// it turns at full torque than the gearbox, in radians a second.
    float m_inertia = 0.0008f;
    float m_clutchSlip = 6.0f;
    /// The deceleration that the brakes manage, against gravity, and the share of the front ones.
    float m_braking = 1.5f;
    float m_frontBrakes = 0.6f;
    /// How far a wheel moves up from where it rests before its spring is fully in, in metres, and how quickly it swings
    /// on that, in hertz.
    float m_travel = 0.075f;
    float m_springFrequency = 1.6f;
    /// How much more its tyres grip than ordinary road tyres.
    float m_grip = 1.0f;
    /// How far it leans into a turn on two wheels, in radians; 0 on more.
    float m_lean = 0.0f;
};

[[nodiscard]] const StyleDriving& drivingOf(Vehicles::BodyStyle style) noexcept;

}  // namespace MakersDozen::Driving
