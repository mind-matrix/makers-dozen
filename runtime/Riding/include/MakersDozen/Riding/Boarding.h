#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "Junk/Animation/PathWarp.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Riding/Mount.h"
#include "MakersDozen/Riding/RiderFigure.h"
#include "MakersDozen/Vehicles/DriverPlace.h"

namespace MakersDozen::Riding {

/// What a hand or a foot goes to while someone gets in, and stays at until it goes to the next.
struct Touch {
    /// What it goes along with.
    enum class Base : std::uint8_t {
        WORLD,
        /// `m_part` of the vehicle.
        PART,
        /// Only for a hand: the shoulder of its arm, while it hangs or is held up. Its axes are those of the hips
        /// without their tilt.
        SHOULDER,
    };

    /// When it sets off, and when it is there, in seconds.
    float m_leaves = 0.0f;
    float m_arrives = 0.0f;
    Base m_base = Base::WORLD;
    Vehicles::Part m_part = Vehicles::Part::BODY;
    /// Of the palm, or of the place under the ball of the foot, relative to the base.
    Junk::Core::Transform m_place{};
    /// How far a hand can slide from there when it is out of reach, relative to the base.
    Junk::Core::Vec3 m_slides{};
    /// How far aside of the straight way it is halfway there, in the space of the vehicle.
    Junk::Core::Vec3 m_over{};
    /// How far the knee points outwards halfway there, in radians, on top of what it does before and after.
    float m_out = 0.0f;
    /// How much a foot hangs from its shin on the way there, rather than keep its sole to the ground, from 0 to 1.
    float m_hangs = 0.0f;
    /// How thick what a hand closes around is, in metres; a hand that is only laid down stays flat.
    float m_radius = 0.0f;
    bool m_closes = false;
    /// Whether that is a bar, which the hand can turn around to go along with its forearm.
    bool m_isBar = false;
};

/// How the body is held at a moment of getting in, in the space of the vehicle.
struct BodyKey {
    float m_time = 0.0f;
    /// The middle between the hip joints.
    Junk::Core::Vec3 m_hips{};
    /// Which way the hips face, in radians to the left of ahead.
    float m_heading = 0.0f;
    /// How far the body bends forwards from the hips up, and the pelvis leans to its left, in radians.
    float m_bend = 0.0f;
    float m_side = 0.0f;
};

/// How far the driver's door stands open at a moment, from 0 to 1.
struct DoorKey {
    float m_time = 0.0f;
    float m_open = 0.0f;
};

/// Getting in, from standing beside the vehicle to sitting in it with the hands at the controls. Backwards it is
/// getting out.
struct BoardingPlan {
    /// How long it takes; 0 for one that is seated at once.
    float m_seconds = 0.0f;
    std::vector<BodyKey> m_body;
    /// Of the left hand and the right one, and of the feet.
    std::array<std::vector<Touch>, 2> m_hands{};
    std::array<std::vector<Touch>, 2> m_feet{};
    std::vector<DoorKey> m_door;
    /// How far the knees point outwards once the driver sits.
    float m_kneesOut = 0.0f;

    [[nodiscard]] BodyKey bodyAt(float time) const;
    [[nodiscard]] float doorAt(float time) const;
};

/// Where someone stands before getting in and after getting out.
struct BoardingSpot {
    /// In the space of the vehicle, on the floor.
    Junk::Animation::Standing m_standing{};
    /// Where the places under the balls of the feet are in the world.
    std::array<Junk::Core::Transform, 2> m_balls{};
};

/// A seat such as a bench or a chair, `height` metres high, for someone with the measures `body`, who sits with the
/// hands on the thighs and the feet on the floor. Its space has the origin on the floor under the hips and looks along
/// +Z.
[[nodiscard]] Vehicles::DriverPlace seatPlaceOf(const RiderMeasures& body, float height);

/// Where someone with the measures `body` stands to get into a vehicle with `place`, on a floor `ground` metres above
/// the origin of the vehicle.
[[nodiscard]] Junk::Animation::Standing
boardingSpotOf(const Vehicles::DriverPlace& place, const RiderMeasures& body, float ground);

/// How someone with the measures `body` gets from `from` into the vehicle.
[[nodiscard]] BoardingPlan
boardingPlanOf(const Vehicles::DriverPlace& place, const RiderMeasures& body, const BoardingSpot& from);

/// Whether whoever sits in `place` keeps the vehicle upright with the left foot on the ground while it stands.
[[nodiscard]] bool isStoodBeside(const Vehicles::DriverPlace& place);

/// The transform of a palm that holds `hold`, and of the place under a ball that stands on `hold`, on the resting part.
[[nodiscard]] Junk::Core::Transform palmAt(const Vehicles::HandHold& hold);
[[nodiscard]] Junk::Core::Transform ballAt(const Vehicles::FootHold& hold);

}  // namespace MakersDozen::Riding
