#pragma once

#include <array>
#include <cstddef>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"

namespace MakersDozen::Vehicles {

/// The most wheels a vehicle has, counting two tyres next to each other as one.
inline constexpr std::size_t MOST_WHEELS = 2 * MOST_AXLES;

/// The index of the wheel at the left or the right of the axle `axle`.
[[nodiscard]] constexpr std::size_t wheelIndex(std::size_t axle, bool isLeft) noexcept {
    return 2 * axle + (isLeft ? 0 : 1);
}

/// Where a wheel is on its vehicle.
struct WheelPlace {
    /// Its middle, in the space of the `VehicleFrame`.
    Junk::Core::Vec3 m_middle{};
    /// How far it is steered in radians, positive to the left.
    float m_steer = 0.0f;
    /// How far it has rolled forwards in radians.
    float m_roll = 0.0f;
};

/// Where a vehicle and its wheels are.
struct VehiclePlace {
    /// Takes the space of the `VehicleFrame` to the world.
    Junk::Core::Transform m_body{};
    /// The wheels, by `wheelIndex`.
    std::array<WheelPlace, MOST_WHEELS> m_wheels{};
};

/// The place of a vehicle with the measures `frame` that stands or drives on level springs at `body`, its front wheels
/// steered by `steer` radians, positive to the left, after it has driven `travelled` metres.
[[nodiscard]] VehiclePlace
levelPlace(const VehicleFrame& frame, const Junk::Core::Transform& body, float steer = 0.0f, float travelled = 0.0f);

}  // namespace MakersDozen::Vehicles
