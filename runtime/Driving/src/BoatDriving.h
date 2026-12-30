#pragma once

#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Water/FloatingHull.h"

namespace MakersDozen::Driving {

/// What a boat drives like, beyond its `StyleDriving`.
struct BoatDriving {
    /// How much of the power of its motor or its crew pushes the boat.
    float m_efficiency = 0.5f;
    /// How fast the water is that they push astern while the boat stands still, in metres a second: the slower, the
    /// harder they push then.
    float m_wash = 7.0f;
    /// How far it steers at most, in radians.
    float m_widestSteer = 0.5f;
    /// The area of what steers it besides the push of its motor, where the boat has no rudder, in square metres.
    float m_skeg = 0.0f;
    /// How soon it stops turning by itself, in one over seconds.
    float m_steadies = 1.0f;
    /// How high its centre of mass is above still water, with the crew, in metres.
    float m_massHeight = 0.2f;
    /// What of its crew leans out, in kilograms, and how far to the side it does where the boat has no better place for
    /// that, in metres.
    float m_crew = 80.0f;
    float m_lean = 0.1f;
    /// How far it banks into a hard turn when it is fast, in radians; 0 for a boat that is never that fast.
    float m_banks = 0.0f;
    /// How far back its weight shifts when it is fast, which lifts its bow, in metres.
    float m_trims = 0.0f;
    Water::HullNature m_nature{};
    /// How fast it goes in metres a second with its usual motor or crew in calm water, or with its usual sails and a
    /// wind of 4.5 metres a second from the side.
    float m_topSpeed = 5.0f;
};

[[nodiscard]] const BoatDriving& boatDrivingOf(Vehicles::BodyStyle style) noexcept;

}  // namespace MakersDozen::Driving
