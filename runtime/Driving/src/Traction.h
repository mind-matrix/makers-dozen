#pragma once

#include <vector>

#include "Junk/Physics/Vehicle.h"

namespace MakersDozen::Driving {

/// How hard the engine of a cycle may pull before its front wheels leave the ground or its driven ones spin.
class Traction final {
public:
    /// For the vehicle `desc`.
    explicit Traction(const Junk::Physics::VehicleDesc& desc);

    /// The most torque, in newton metres, that the engine may give in the gear `gear`, as `Vehicle::gear` counts them.
    [[nodiscard]] float mostTorque(int gear) const noexcept;

private:
    /// The most torque on the driven wheels together, in newton metres.
    float m_atWheels = 0.0f;
    /// How many times each forward gear multiplies the engine's torque.
    std::vector<float> m_ratios;
};

}  // namespace MakersDozen::Driving
