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
    /// The lid of the boot, the tailgate, the flap of a load bed, the left one of two rear doors or the saddle of a
    /// cycle with room beneath it.
    BOOT,
    /// The right one of two rear doors.
    BOOT_RIGHT,
    DOOR_FRONT_LEFT,
    DOOR_FRONT_RIGHT,
    DOOR_REAR_LEFT,
    DOOR_REAR_RIGHT,
    BUMPER_FRONT,
    /// The rear bumper, or what holds the number plate of a cycle.
    BUMPER_REAR,
    /// The steering wheel, the handlebars of a cycle or a jet ski with what turns along with them, or the bar between
    /// the tillers of two rudders.
    STEERING_WHEEL,
    /// The mirrors at the sides, which hang on the front doors, or on the handlebars.
    MIRROR_LEFT,
    MIRROR_RIGHT,
    /// The cranks and the pedals of a bicycle.
    CRANKS,
    /// What is under the bonnet, which is only drawn while it is seen (`VehicleRig::isCovered`).
    ENGINE,
    /// The wings of an aircraft with the engines on them, its tail with the fin, and the glass over a pilot who sits
    /// beneath it.
    WING_LEFT,
    WING_RIGHT,
    TAIL,
    CANOPY,
    /// The motor on the stern of a boat, or the nozzle of a jet ski, which turns to steer it.
    OUTBOARD,
    /// The propeller of a boat, which hangs on its outboard motor where it has one, or that of an aircraft: the left
    /// or only one, and the right one.
    PROPELLER,
    PROPELLER_RIGHT,
    /// The rudder of a boat with its tiller or that of an aircraft, and the right one of two.
    RUDDER,
    RUDDER_RIGHT,
    /// The oars of a rowing boat. The left one is the paddle of a kayak.
    OAR_LEFT,
    OAR_RIGHT,
    /// The spar along the foot of the sail behind the mast, which turns around the mast.
    BOOM,
    /// The sail behind the mast, which hangs on the boom, and the one ahead of it.
    MAINSAIL,
    JIB,
    /// The ropes that hold the boom, which are as long as it takes.
    MAINSHEET,
    /// The head of the rotor that lifts a helicopter, the blades on it, and the rotor at its tail.
    ROTOR,
    ROTOR_BLADES,
    TAIL_ROTOR,
    /// The flaps at the rear of an aircraft's wings: the outer ones that roll it, and the inner ones that give it lift
    /// while it is slow.
    AILERON_LEFT,
    AILERON_RIGHT,
    FLAP_LEFT,
    FLAP_RIGHT,
    /// What points the nose of an aircraft up and down.
    ELEVATOR_LEFT,
    ELEVATOR_RIGHT,
    /// The legs of an undercarriage that folds, and the doors at both sides of the front one.
    GEAR_FRONT,
    GEAR_LEFT,
    GEAR_RIGHT,
    GEAR_DOOR_LEFT,
    GEAR_DOOR_RIGHT,
    COUNT,
};

inline constexpr std::size_t PART_COUNT = static_cast<std::size_t>(Part::COUNT);

/// Some of the parts of a vehicle: bit `i` stands for the `Part` `i`.
using PartSet = std::uint64_t;

/// The set with nothing but `part`.
[[nodiscard]] constexpr PartSet setOf(Part part) noexcept {
    return PartSet{1} << static_cast<std::uint32_t>(part);
}

/// How a part is fixed to the body.
struct RigPart {
    /// Whether the vehicle has the part.
    bool m_isThere = false;
    /// The point it turns around, and the axis, with a positive angle opening it.
    Junk::Core::Vec3 m_pivot{};
    Junk::Core::Vec3 m_axis{0.0f, 1.0f, 0.0f};
    /// The angle in radians at which it is wide open; 0 for a part that does not open. An undercarriage opens by
    /// folding up.
    float m_widest = 0.0f;
    /// Whether a crash can tear it off.
    bool m_comesOff = false;
    /// The part that it hangs on and goes along with, one before it in `Part`.
    Part m_carrier = Part::BODY;
    /// How far it slides while it opens.
    Junk::Core::Vec3 m_slide{};
};

/// How what is behind a wheel, and does not turn with it, follows the wheel.
enum class HubKind : std::uint32_t {
    /// It steers with it.
    UPRIGHT,
    /// It is the lower end of a fork: it slides along the axis of `Part::STEERING_WHEEL` and turns around it.
    FORK,
    /// It is an arm that swings around its hinge.
    ARM,
};

/// The hub of the left or only wheel of an axle.
struct HubRig {
    HubKind m_kind = HubKind::UPRIGHT;
    /// Where an arm is hinged. One that swings sideways has it beside the wheel, and one that swings lengthways ahead
    /// of or behind it.
    Junk::Core::Vec3 m_hinge{};
};

/// How the crew of a boat drives it.
enum class StrokeKind : std::uint32_t {
    NONE,
    /// With an oar in a rowlock at each side.
    ROWED,
    /// With a paddle that has a blade at both ends.
    PADDLED,
};

/// The places on a vehicle that move or carry something.
struct VehicleRig {
    std::array<RigPart, PART_COUNT> m_parts{};
    /// How much farther `Part::STEERING_WHEEL` turns than the front wheels.
    float m_steeringRatio = 13.0f;
    /// The hubs of the front wheels, and those of the others.
    std::array<HubRig, 2> m_hubs{};
    StrokeKind m_stroke = StrokeKind::NONE;
    /// Where `Part::MAINSHEET` meets the boom while that is amidships.
    Junk::Core::Vec3 m_sheetHead{};
    /// Where a driver's hips are, and those of the front passenger, or of the one behind the rider.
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

    /// Whether `part` is out of sight while all that `isCover` holds for is where it belongs.
    [[nodiscard]] static constexpr bool isCovered(Part part) noexcept {
        return part == Part::ENGINE;
    }

    /// Whether `part` hides what is under the bonnet.
    [[nodiscard]] static constexpr bool isCover(Part part) noexcept {
        return part == Part::BONNET || part == Part::BUMPER_FRONT;
    }

    /// Whether `part` is a set of blades that blur to a disc while they turn fast.
    [[nodiscard]] static constexpr bool isBladed(Part part) noexcept {
        return part == Part::PROPELLER || part == Part::PROPELLER_RIGHT || part == Part::ROTOR_BLADES ||
               part == Part::TAIL_ROTOR;
    }

    /// Whether `part` moves so far while the vehicle drives that it shows from any distance.
    [[nodiscard]] static constexpr bool isSwinging(Part part) noexcept {
        return (part >= Part::OAR_LEFT && part <= Part::JIB) || isBladed(part) ||
               (part >= Part::GEAR_FRONT && part <= Part::GEAR_DOOR_RIGHT);
    }

    /// The leg that the wheel at the left or the right of the axle `axle` is on; the body where it is on none.
    [[nodiscard]] Part legOf(std::size_t axle, bool isLeft) const noexcept {
        const Part leg = axle == 0 ? Part::GEAR_FRONT : isLeft ? Part::GEAR_LEFT : Part::GEAR_RIGHT;
        return (*this)[leg].m_isThere ? leg : Part::BODY;
    }

    /// Whether `part` turns while the vehicle drives, by itself or along with the one that it hangs on.
    [[nodiscard]] bool isMoving(Part part) const noexcept {
        const Part carrier = (*this)[part].m_carrier;
        const auto turns = [](Part which) {
            return which == Part::STEERING_WHEEL || which == Part::OUTBOARD || which == Part::RUDDER ||
                   which == Part::RUDDER_RIGHT;
        };
        return turns(part) || turns(carrier) || part == Part::CRANKS || part >= Part::MAINSHEET || isSwinging(part);
    }
};

}  // namespace MakersDozen::Vehicles
