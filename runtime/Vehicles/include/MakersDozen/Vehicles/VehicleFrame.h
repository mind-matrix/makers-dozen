#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/Curve.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Vehicles {

/// The most axles a vehicle has.
inline constexpr std::size_t MOST_AXLES = 3;

/// A pair of wheels.
struct Axle {
    /// How far ahead of the middle of the vehicle it is.
    float m_along = 0.0f;
    /// How far the middles of its tyres are from the middle of the vehicle.
    float m_across = 0.75f;
    bool m_steers = false;
    bool m_isDriven = false;
    /// Whether there are two tyres on each side.
    bool m_isTwin = false;
};

/// What stands behind the cabin.
enum class RearKind : std::uint32_t {
    /// A boot under a lid.
    BOOT,
    /// Nothing: the cabin reaches the tail, which opens as one door.
    TAILGATE,
    /// An open bed with a flap.
    BED,
    /// Two doors at the end of a cargo room.
    BARN_DOORS,
    /// A box on a frame of its own.
    BOX,
};

/// The measures of a vehicle, in metres. Its origin lies on the ground halfway between the first and the last axle; x
/// points to its left, y up and z ahead.
struct VehicleFrame {
    BodyStyle m_style = BodyStyle::SALOON;
    RearKind m_rear = RearKind::BOOT;
    std::array<Axle, MOST_AXLES> m_axles{};
    std::size_t m_axleCount = 2;
    std::uint32_t m_doorsPerSide = 2;
    /// Whether the sides of the cabin are glass behind the last door.
    bool m_hasRearSideGlass = true;

    float m_wheelRadius = 0.33f;
    float m_rimRadius = 0.22f;
    float m_tyreWidth = 0.21f;
    /// How far the edge of a wheel arch is from the middle of the wheel.
    float m_archRadius = 0.38f;
    /// How far the body stands out around the arches, and over what width.
    float m_flare = 0.015f;
    float m_flareWidth = 0.16f;

    /// Where the body begins and ends, and where the whole vehicle does.
    float m_nose = 2.2f;
    float m_hullTail = -2.4f;
    float m_tail = -2.4f;
    /// The underside of the doors' sills.
    float m_sill = 0.18f;
    float m_halfWidth = 0.9f;
    /// How far the sides have drawn in at the ends of the body, against its half width.
    float m_noseTaper = 0.055f;
    float m_tailTaper = 0.05f;
    float m_roofHeight = 1.45f;
    /// Half the width of the roof against that of the body.
    float m_roofShare = 0.7f;
    /// How much narrower the roof is at its rear end than in its middle, against its width.
    float m_narrowing = 0.05f;

    /// The top edge of the body's sides, along the vehicle.
    Curve m_waist{};
    /// How far the shoulder reaches inwards at the top of the sides, and how high it is there. Towards the nose and the
    /// tail it gets lower.
    float m_shoulderReach = 0.06f;
    float m_shoulderHeight = 0.11f;
    /// How far the sides draw in under the shoulder.
    float m_hollow = 0.018f;
    /// The exponents of the curves around the nose and the tail; 2 is an ellipse and more is squarer.
    float m_noseSquareness = 3.0f;
    float m_tailSquareness = 3.2f;
    /// How far the nose leans back between the bumper and the bonnet.
    float m_noseLean = 0.08f;
    /// How far the nose is behind the bumper that it stands on.
    float m_noseStep = 0.0f;
    /// How much higher the middle of the bonnet is than its edges, and how much of that is pressed into it.
    float m_crown = 0.045f;
    float m_pressed = 0.024f;
    /// How much lower the roof is at its rear edge than at its highest point.
    float m_roofFall = 0.05f;

    /// Along the vehicle: the lower and the upper edge of the windscreen, then of the rear window, in the middle.
    float m_cowl = 0.85f;
    float m_roofFront = 0.2f;
    float m_roofRear = -0.95f;
    float m_rearBase = -1.6f;
    /// The seams at the sides: before the first door, behind it, and behind the second.
    std::array<float, 3> m_doorSeams{};
    /// Where the seam behind the last door is at the top of the side; from the rear arch up it bends back to there.
    float m_doorEndTop = -0.9f;
    /// Where the side windows end, at their foot and at their top.
    float m_windowEnd = -1.3f;
    float m_windowEndTop = -1.2f;

    /// How high the shoulder is at `along`.
    [[nodiscard]] float shoulderHeightAt(float along) const noexcept;
    /// How much of the side's shape the body has at `along`, from 0 at its nose and its tail to 1 between the axles.
    [[nodiscard]] float sideShareAt(float along) const noexcept;
    /// Half the width of the body at `along`, without the arches.
    [[nodiscard]] float halfWidthAt(float along) const noexcept;
    [[nodiscard]] float wheelbase() const noexcept;
    [[nodiscard]] const Axle& frontAxle() const noexcept;
    [[nodiscard]] const Axle& lastAxle() const noexcept;
    /// The middle of the wheel of the axle `axle`, at the left or the right.
    [[nodiscard]] Junk::Core::Vec3 wheelMiddle(std::size_t axle, bool isLeft) const noexcept;
    /// How high the floor of the cabin is.
    [[nodiscard]] float floorHeight() const noexcept;
};

/// The measures of the vehicle that `recipe` describes. Whatever the recipe's numbers, the arches clear the wheels, the
/// doors fit between the arches and the roof is above the shoulders.
[[nodiscard]] VehicleFrame frameOf(const VehicleRecipe& recipe);

}  // namespace MakersDozen::Vehicles
