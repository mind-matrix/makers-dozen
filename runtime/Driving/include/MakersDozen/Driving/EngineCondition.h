#pragma once

namespace MakersDozen::Driving {

/// How well the engine of a vehicle is.
struct EngineCondition {
    /// From 0 for sound to 1 for wrecked, which no longer runs.
    float m_damage = 0.0f;
    /// That of its coolant, in degrees Celsius.
    float m_temperature = 90.0f;
    /// The share of its full power that it still gives.
    float m_power = 1.0f;
    /// Whether it got so hot that it gives little power until it has cooled down.
    bool m_isOverheated = false;
};

}  // namespace MakersDozen::Driving
