#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "Junk/Core/Aabb.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/Curve.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Vehicles {

/// The most axles a vehicle has.
inline constexpr std::size_t MOST_AXLES = 3;

/// A pair of wheels, or a single one.
struct Axle {
    float m_wheelRadius = 0.33f;
    float m_rimRadius = 0.22f;
    float m_tyreWidth = 0.21f;
    /// How far ahead of the middle of the vehicle it is.
    float m_along = 0.0f;
    /// How far the middles of its tyres are from the middle of the vehicle.
    float m_across = 0.75f;
    bool m_steers = false;
    bool m_isDriven = false;
    /// Whether there are two tyres on each side.
    bool m_isTwin = false;
    /// Whether it is one wheel in the middle of the vehicle, which counts as its left one.
    bool m_isSingle = false;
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

/// The measures of a cycle beyond those of other vehicles, in metres and in the space of its `VehicleFrame`.
struct CycleMeasures {
    /// The upper end of the axis that its handlebars turn around, and the way that points, upwards. On two wheels the
    /// fork and the front wheel turn around it too.
    Junk::Core::Vec3 m_head{};
    Junk::Core::Vec3 m_headAxis{0.0f, 1.0f, 0.0f};
    /// The middle of the left grip.
    Junk::Core::Vec3 m_grip{};
    /// The middle of the saddle, on top.
    Junk::Core::Vec3 m_saddle{};
    /// The left foot rest.
    Junk::Core::Vec3 m_peg{};
    /// Where the arm of the left rear wheel is hinged, and that of the left front one on a quad bike.
    Junk::Core::Vec3 m_rearHinge{};
    Junk::Core::Vec3 m_frontHinge{};
    /// Half the width between the knees of the rider.
    float m_halfBody = 0.0f;
};

/// A piece of the bottom of a hull with what is above it.
struct HullPatch {
    Junk::Core::Vec3 m_middle{};
    /// The way it faces, of length 1.
    Junk::Core::Vec3 m_normal{0.0f, -1.0f, 0.0f};
    /// How large it is seen from above, in square metres.
    float m_area = 0.0f;
    /// How far the hull reaches up from it.
    float m_height = 0.0f;
};

/// The room inside a hull, which no water gets into: how wide it is at evenly spaced places along the hull, and at
/// evenly spaced heights.
struct HullRoom {
    static constexpr std::size_t PLACES = 16;
    static constexpr std::size_t HEIGHTS = 8;

    float m_rear = 0.0f;
    float m_front = 0.0f;
    float m_bottom = 0.0f;
    float m_top = 0.0f;
    /// Half the width, the heights of a place next to each other. Beyond the ends of the room it is below 0, so that it
    /// is 0 where the room ends between two places.
    std::array<std::array<float, HEIGHTS>, PLACES> m_halfWidths{};
};

/// A flat thing that water or wind flows along, such as a rudder, a keel or a sail.
struct BladeMeasures {
    /// The middle of what the flow presses on; of a sail, while it is amidships.
    Junk::Core::Vec3 m_middle{};
    /// In square metres; 0 for a boat without it.
    float m_area = 0.0f;
    /// How high it is against its mean width: the higher, the less it holds back.
    float m_slenderness = 1.0f;
};

/// The measures of a boat beyond those of other vehicles, in the space of its `VehicleFrame`.
struct BoatMeasures {
    std::vector<HullPatch> m_patches{};
    /// What it weighs with its crew, in kilograms, and the middle of the water that it presses away then.
    float m_load = 0.0f;
    Junk::Core::Vec3 m_buoyancy{};
    /// Whether it is open, so that its inside is seen, and the room there. A boat with two hulls has none.
    bool m_isOpen = false;
    HullRoom m_room{};
    /// Where its propeller or its jet pushes, or the middle between its oars.
    Junk::Core::Vec3 m_push{};
    BladeMeasures m_rudder{};
    /// The keel or the board that keeps it from drifting sideways, or the hull itself where it has neither.
    BladeMeasures m_keel{};
    BladeMeasures m_mainSail{};
    BladeMeasures m_jib{};
    /// The lower and the upper end of the mast.
    Junk::Core::Vec3 m_mastFoot{};
    Junk::Core::Vec3 m_mastTop{};
    /// Where the hips of the one who steers are, and how far to the side they can move against the wind.
    Junk::Core::Vec3 m_crew{};
    float m_hiking = 0.0f;
};

/// A slice across the fuselage of an aircraft.
struct FuselageSlice {
    float m_along = 0.0f;
    float m_halfWidth = 0.0f;
    float m_low = 0.0f;
    float m_high = 0.0f;
};

inline constexpr std::size_t FUSELAGE_SLICES = 10;

/// The corners of a wing, a tailplane or a fin.
struct PlateMeasures {
    Junk::Core::Vec3 m_rootFront{};
    Junk::Core::Vec3 m_rootRear{};
    Junk::Core::Vec3 m_tipFront{};
    Junk::Core::Vec3 m_tipRear{};
    /// How thick it is at its root.
    float m_thick = 0.0f;
};

/// The measures of an aircraft beyond those of other vehicles, in the space of its `VehicleFrame`, whose width and
/// height are those of the fuselage. What a seaplane floats on is in its `BoatMeasures`.
struct AircraftMeasures {
    /// What it weighs in flight, in kilograms.
    float m_load = 0.0f;
    /// How far the tips of its wings are from the middle, and the middle of the left wing; 0 for a helicopter.
    float m_halfSpan = 0.0f;
    Junk::Core::Vec3 m_wing{};
    /// The area of both wings in square metres.
    float m_wingArea = 0.0f;
    /// Its fuselage, from its tail to its nose.
    std::array<FuselageSlice, FUSELAGE_SLICES> m_slices{};
    /// The left wing, the left half of its tailplane and its fin.
    PlateMeasures m_wingPlate{};
    PlateMeasures m_tailPlate{};
    PlateMeasures m_finPlate{};
    /// What is around the engine on the left wing; empty for an aircraft without one there.
    Junk::Core::Aabb m_nacelle{};
    /// The upper end of its fin, and how far its tailplane reaches to each side.
    Junk::Core::Vec3 m_finTop{};
    float m_tailReach = 0.0f;
    /// The middle of the rotor and that of the one at the tail, with their radii; 0 for an aircraft without them.
    Junk::Core::Vec3 m_rotor{};
    float m_rotorRadius = 0.0f;
    Junk::Core::Vec3 m_tailRotor{};
    float m_tailRotorRadius = 0.0f;
    /// Where its engines push it: the left or only one, whose right one is on the other side.
    Junk::Core::Vec3 m_thrust{};
    /// The radius of its propellers; 0 for a jet.
    float m_propellerRadius = 0.0f;
    /// The rear and the front end of the left skid that a helicopter without wheels stands on.
    std::array<Junk::Core::Vec3, 2> m_skid{};
};

/// The measures of a vehicle, in metres. Its origin lies on the ground halfway between the first and the last axle, or
/// for a boat or a seaplane, in the middle of its hull's length on the surface of still water; x points to its left, y
/// up and z ahead.
struct VehicleFrame {
    BodyStyle m_style = BodyStyle::SALOON;
    RearKind m_rear = RearKind::BOOT;
    std::array<Axle, MOST_AXLES> m_axles{};
    /// 0 for a boat, a seaplane and a helicopter on skids.
    std::size_t m_axleCount = 2;
    std::uint32_t m_doorsPerSide = 2;
    /// Whether the sides of the cabin are glass behind the last door.
    bool m_hasRearSideGlass = true;

    /// Where the middle of its engine is.
    Junk::Core::Vec3 m_engine{};
    /// How deep crashes crush it, against a car.
    float m_softness = 1.0f;
    /// Only for a cycle.
    CycleMeasures m_cycle{};
    /// Only for a boat or a seaplane.
    BoatMeasures m_boat{};
    /// Only for an aircraft.
    AircraftMeasures m_aircraft{};

    /// How far the edge of a wheel arch is from the middle of the wheel.
    float m_archRadius = 0.38f;
    /// How far the body stands out around the arches, and over what width.
    float m_flare = 0.015f;
    float m_flareWidth = 0.16f;

    /// Where the body begins and ends, and where the whole vehicle does.
    float m_nose = 2.2f;
    float m_hullTail = -2.4f;
    float m_tail = -2.4f;
    /// The height of its lowest point: that of the ground, or the foot of a boat's hull.
    float m_bottom = 0.0f;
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
    /// The space it takes with its wings, its rotors and its mast, from the ground or its waterline up.
    [[nodiscard]] Junk::Core::Aabb extent() const noexcept;
    [[nodiscard]] const Axle& frontAxle() const noexcept;
    [[nodiscard]] const Axle& lastAxle() const noexcept;
    /// The middle of the wheel of the axle `axle`, at the left or the right.
    [[nodiscard]] Junk::Core::Vec3 wheelMiddle(std::size_t axle, bool isLeft) const noexcept;
    /// Whether the axle `axle` has a wheel at the left or the right.
    [[nodiscard]] bool hasWheel(std::size_t axle, bool isLeft) const noexcept;
    /// How high the floor of the cabin is.
    [[nodiscard]] float floorHeight() const noexcept;
};

/// The measures of the vehicle that `recipe` describes. Whatever the recipe's numbers, the arches clear the wheels, the
/// doors fit between the arches and the roof is above the shoulders.
[[nodiscard]] VehicleFrame frameOf(const VehicleRecipe& recipe);

}  // namespace MakersDozen::Vehicles
