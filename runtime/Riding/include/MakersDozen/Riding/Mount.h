#pragma once

#include <array>
#include <cstddef>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/Vehicle.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"

namespace MakersDozen::Riding {

/// Where a vehicle and its parts are at a moment, for someone who rides it.
struct Mount {
    /// Takes the space of the `Vehicles::VehicleFrame` to the world.
    Junk::Core::Transform m_body{};
    /// In metres a second, in the world.
    Junk::Core::Vec3 m_velocity{};
    /// `Vehicles::Vehicle::placeOf` each part.
    std::array<Junk::Core::Transform, Vehicles::PART_COUNT> m_parts{};

    [[nodiscard]] Junk::Core::Transform& operator[](Vehicles::Part part) noexcept {
        return m_parts[static_cast<std::size_t>(part)];
    }
    [[nodiscard]] const Junk::Core::Transform& operator[](Vehicles::Part part) const noexcept {
        return m_parts[static_cast<std::size_t>(part)];
    }
};

/// `vehicle`, which is shown at `body` and moves at `velocity`.
[[nodiscard]] Mount
mountOf(const Vehicles::Vehicle& vehicle, const Junk::Core::Transform& body, const Junk::Core::Vec3& velocity);

}  // namespace MakersDozen::Riding
