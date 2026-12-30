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

/// How an oar has turned in its rowlock, or a paddle around its middle, against where it is at rest.
struct OarPlace {
    /// How far its blade is swept towards the stern, in radians; for a paddle that of the left blade.
    float m_sweep = 0.0f;
    /// How far that blade is let down, in radians.
    float m_dip = 0.0f;
    /// How far it has turned around its own shaft, in radians.
    float m_feather = 0.0f;
    /// How much higher a paddle is held, in metres.
    float m_lift = 0.0f;
};

/// Where the moving parts of a boat are.
struct BoatPlace {
    /// How far the motor or the rudder steers to the left, in radians.
    float m_steer = 0.0f;
    /// How far the propeller has turned, in radians.
    float m_propeller = 0.0f;
    /// How far the boom and the rear corner of the jib are out to the left, in radians.
    float m_boom = 0.0f;
    float m_jib = 0.0f;
    /// How the sails are filled: 1 bellies them to the left, -1 to the right, and 0 leaves them flat.
    float m_mainFill = 1.0f;
    float m_jibFill = 1.0f;
    /// The oars at the left and at the right.
    std::array<OarPlace, 2> m_oars{};
};

/// Where a vehicle, its wheels and its moving parts are.
struct VehiclePlace {
    /// Takes the space of the `VehicleFrame` to the world.
    Junk::Core::Transform m_body{};
    /// The wheels, by `wheelIndex`.
    std::array<WheelPlace, MOST_WHEELS> m_wheels{};
    BoatPlace m_boat{};
};

/// The place of a vehicle with the measures `frame` that stands or drives on level springs at `body`, its front wheels
/// steered by `steer` radians, positive to the left, after it has driven `travelled` metres. A boat has its sails out
/// to the left as in a wind from the right.
[[nodiscard]] VehiclePlace
levelPlace(const VehicleFrame& frame, const Junk::Core::Transform& body, float steer = 0.0f, float travelled = 0.0f);

}  // namespace MakersDozen::Vehicles
