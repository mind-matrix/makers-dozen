#pragma once

#include <array>
#include <cstdint>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Vehicles/VehicleRig.h"

namespace MakersDozen::Vehicles {

/// How someone sits at the controls of a vehicle.
enum class Posture : std::uint8_t {
    /// On a seat with a back, the feet ahead.
    CHAIR,
    /// On a bench or on the edge of a boat, with nothing behind.
    BENCH,
    /// On a saddle, with a leg at each side.
    SADDLE,
    /// On the floor of a boat, the legs stretched out ahead.
    FLOOR,
};

/// How someone gets to the controls of a vehicle and away from them.
enum class WayIn : std::uint8_t {
    /// Through a door that is hinged ahead of the seat.
    DOOR,
    /// By swinging a leg over the saddle.
    OVER_SADDLE,
    /// By stepping into the boat from a landing stage beside it.
    OVER_SIDE,
    /// By a ladder or stairs that the vehicle does not have.
    LADDER,
    /// By sitting down on it with the back to it, as on a bench.
    FRONT,
};

/// Where a hand holds one of the controls while that is at rest.
struct HandHold {
    /// What it goes along with.
    Part m_part = Part::BODY;
    /// The middle of the bar inside of the hand.
    Junk::Core::Vec3 m_place{};
    /// How thick the bar is there, from its middle out, in metres.
    float m_radius = 0.015f;
    /// Which way the palm is from the bar, and which way the fingers point where they leave the palm.
    Junk::Core::Vec3 m_out{0.0f, 1.0f, 0.0f};
    Junk::Core::Vec3 m_fingers{0.0f, 0.0f, 1.0f};
    /// How far along the bar the hand can slide when its end goes out of reach, in the space of the part.
    Junk::Core::Vec3 m_slides{};
    /// Whether the hand lies on a thing, such as the knee, rather than close around it.
    bool m_isFlat = false;
};

/// Where a foot stands on something: the place under its ball, and which way its toes point.
struct FootHold {
    Part m_part = Part::BODY;
    Junk::Core::Vec3 m_place{};
    Junk::Core::Vec3 m_toes{0.0f, 0.0f, 1.0f};
};

/// Where the one who drives a vehicle is, in the space of its `VehicleFrame`. What there are two of comes left first,
/// as that person sees it.
struct DriverPlace {
    Posture m_posture = Posture::CHAIR;
    /// The middle between the hip joints, and which way the driver faces, in radians to the left of ahead.
    Junk::Core::Vec3 m_hips{};
    float m_heading = 0.0f;
    /// How far the back of the seat leans back, in radians.
    float m_lean = 0.0f;
    std::array<HandHold, 2> m_hands{};
    std::array<FootHold, 2> m_feet{};

    WayIn m_wayIn = WayIn::DOOR;
    /// 1 where the driver gets in from the left and -1 from the right.
    float m_side = 1.0f;
    /// The door, where there is one: the middle of its handle, that of its inside, by which it is pulled shut, both
    /// while it is shut, and how high its opening reaches.
    Part m_door = Part::BODY;
    Junk::Core::Vec3 m_handle{};
    Junk::Core::Vec3 m_pull{};
    float m_doorTop = 0.0f;
    /// How far along the vehicle the door is hinged.
    float m_hinge = 0.0f;
    /// How high the floor is that the feet stand on inside, and what they step over to get there.
    float m_floor = 0.0f;
    float m_sill = 0.0f;
    /// How far the vehicle reaches to the side where the driver gets in.
    float m_edge = 0.0f;
    /// Whether there is room ahead of a saddle for a leg to go through, rather than over it.
    bool m_isStepThrough = false;
    /// Whether one sees the driver through the windows; the cabins of large aircraft are not made.
    bool m_isSeen = true;
};

/// Where the driver of what `recipe` describes is.
[[nodiscard]] DriverPlace driverPlaceOf(const VehicleRecipe& recipe);

}  // namespace MakersDozen::Vehicles
