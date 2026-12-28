#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"

namespace MakersDozen::Vehicles {

/// The parts of a vehicle that move by themselves or come off. Wheels are apart from these.
enum class Part : std::uint32_t {
    /// Everything that is none of the others.
    BODY,
    BONNET,
    /// The lid of the boot, the tailgate, the flap of a load bed or the left one of two rear doors.
    BOOT,
    /// The right one of two rear doors.
    BOOT_RIGHT,
    DOOR_FRONT_LEFT,
    DOOR_FRONT_RIGHT,
    DOOR_REAR_LEFT,
    DOOR_REAR_RIGHT,
    BUMPER_FRONT,
    BUMPER_REAR,
    STEERING_WHEEL,
    /// The mirrors at the sides, which hang on the front doors.
    MIRROR_LEFT,
    MIRROR_RIGHT,
    COUNT,
};

inline constexpr std::size_t PART_COUNT = static_cast<std::size_t>(Part::COUNT);

/// How a part is fixed to the body.
struct RigPart {
    /// Whether the vehicle has the part.
    bool m_isThere = false;
    /// The point it turns around, and the axis, with a positive angle opening it.
    Junk::Core::Vec3 m_pivot{};
    Junk::Core::Vec3 m_axis{0.0f, 1.0f, 0.0f};
    /// The angle in radians at which it is wide open; 0 for a part that does not open.
    float m_widest = 0.0f;
    /// Whether a crash can tear it off.
    bool m_comesOff = false;
    /// The part that it hangs on and goes along with, one before it in `Part`.
    Part m_carrier = Part::BODY;
};

/// The places on a vehicle that move or carry something.
struct VehicleRig {
    std::array<RigPart, PART_COUNT> m_parts{};
    /// Where a driver's hips are, and those of the front passenger.
    Junk::Core::Vec3 m_driver{};
    Junk::Core::Vec3 m_passenger{};
    /// The ends of the exhausts, as many as `m_exhaustCount`. They blow backwards.
    std::array<Junk::Core::Vec3, 4> m_exhausts{};
    std::size_t m_exhaustCount = 0;
    /// The middle of the left head lamp. The right one is on the other side.
    Junk::Core::Vec3 m_headLamp{};
    Junk::Core::Vec3 m_tailLamp{};
    /// Where parts of the game's own are fixed, by `Mount`.
    std::array<Junk::Core::Vec3, static_cast<std::size_t>(Mount::COUNT)> m_mounts{};

    [[nodiscard]] const RigPart& operator[](Part part) const noexcept {
        return m_parts[static_cast<std::size_t>(part)];
    }

    [[nodiscard]] RigPart& operator[](Part part) noexcept {
        return m_parts[static_cast<std::size_t>(part)];
    }
};

}  // namespace MakersDozen::Vehicles
