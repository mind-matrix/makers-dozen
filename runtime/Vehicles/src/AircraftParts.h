#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <vector>

#include "AircraftPlan.h"
#include "BoatParts.h"
#include "ShapeDraft.h"
#include "SmallParts.h"

namespace MakersDozen::Vehicles {

/// Painted sheets with their joints and rivets: large ones and small ones.
inline constexpr Dress LARGE_SHEETS{Finish::PAINT, 1};
inline constexpr Dress SMALL_SHEETS{Finish::PAINT, 2};

/// The same in `colour`, whatever the livery.
[[nodiscard]] constexpr Dress largeSheets(std::uint32_t colour) noexcept {
    return {Finish::OWN, 1, colour};
}

[[nodiscard]] constexpr Dress smallSheets(std::uint32_t colour) noexcept {
    return {Finish::OWN, 2, colour};
}

/// A lamp of `Finish::BEACON`.
[[nodiscard]] constexpr Dress signal(Signal kind) noexcept {
    return {Finish::BEACON, static_cast<std::uint32_t>(kind)};
}

/// The paint of an undercarriage, and the black of rubber edges and of blades.
inline constexpr Dress LEG_PAINT = own(0xC6CACC);
inline constexpr Dress BLADE_BLACK = own(0x1B1C1E);
inline constexpr Dress WARNING_YELLOW = own(0xD9A512);
inline constexpr Dress DARK_ROOM{Finish::UNDERBODY};

/// An aircraft while it is being built.
struct AircraftDraft {
    const VehicleRecipe& m_recipe;
    const AircraftPlan& m_plan;
    const ShapeDetail& m_detail;
    ShapeDraft m_parts{};

    [[nodiscard]] MeshDraft& operator[](Part part) noexcept {
        return m_parts[part].m_solid;
    }

    [[nodiscard]] MeshDraft& glass(Part part) noexcept {
        return m_parts[part].m_glass;
    }

    /// How many pieces a curve gets that has `finest` at the finest level, and at least `least`.
    [[nodiscard]] std::size_t pieces(std::size_t finest, std::size_t least = 3) const noexcept {
        return m_detail.pieces(finest, least);
    }

    /// How many pieces a fuselage with a cabin has around it. It has corners, which too few would cut off.
    [[nodiscard]] std::size_t piecesAround() const noexcept {
        return pieces(48, m_detail.m_isFar ? 9 : 22);
    }

    [[nodiscard]] Junk::Core::Vec3 at(float aside, float height, float station) const noexcept {
        return m_plan.m_stations.at(aside, height, station);
    }

    /// Where `station` is along the aircraft.
    [[nodiscard]] float along(float station) const noexcept {
        return m_plan.m_stations.along(station);
    }
};

/// How a wing or a tail is built.
struct WingBuild {
    /// What stays where it is, and what turns, in the order along the span.
    Part m_part = Part::BODY;
    std::vector<Flap> m_flaps{};
    Dress m_upper{};
    Dress m_lower{};
    /// What the flaps are made as.
    Dress m_flapDress{};
    /// How many quads it has along its span and around each side at the finest level.
    std::size_t m_along = 14;
    std::size_t m_around = 9;
    /// Where it begins along its span.
    float m_first = 0.0f;
    float m_last = 1.0f;
    /// What its leading edge is covered with, and how far back along the chord; 0 for nothing.
    Dress m_edge{};
    float m_edgeWidth = 0.0f;
};

/// Builds the left `wing`, and where it `hasRight`, its mirror image from the parts at the right.
void addWing(AircraftDraft& aircraft, const Wing& wing, const WingBuild& build, bool hasRight);

/// The part at the right that is the mirror image of `part`, or `part` where there is none.
[[nodiscard]] Part rightOf(Part part) noexcept;

/// The left end and the way of the hinge of `flap` on `wing`, as a `RigPart` has them.
struct Hinge {
    Junk::Core::Vec3 m_pivot{};
    Junk::Core::Vec3 m_axis{};
};
[[nodiscard]] Hinge hingeOf(const Wing& wing, const Flap& flap);

/// Lays a sheet on the lower side of `wing`, between these places along its span and its chord.
void addLowerPatch(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Wing& wing,
    std::array<float, 2> span,
    std::array<float, 2> chord,
    Dress dress,
    float proud);

/// How a leg of an undercarriage is made.
struct LegBuild {
    Part m_part = Part::GEAR_FRONT;
    /// How far its axle reaches to the side: to the left of it and to its right.
    std::array<float, 2> m_reach{0.1f, 0.1f};
    /// How far down the leg its brace is fixed.
    float m_braceAt = 0.45f;
    bool m_hasLamp = false;
};

/// Builds `leg` as it stands.
void addLeg(AircraftDraft& aircraft, MeshDraft& draft, const GearLeg& leg, const LegBuild& build);

/// Takes what is built where it is while `leg` is folded to where it is while the leg stands.
void unfold(MeshDraft& draft, const GearLeg& leg);

/// The one or two tyres at the lower end of `leg` with their hubs, around the middle between them.
[[nodiscard]] MeshDraft aircraftWheelOf(const Axle& axle, const GearLeg& leg, const ShapeDetail& detail);

/// The shape of a blade of a propeller or a rotor, along its radius.
struct BladeCut {
    /// Against the radius of the whole.
    float m_out = 0.0f;
    float m_chord = 0.2f;
    float m_thick = 0.12f;
    /// How far it is turned from lying in the plane that it turns in, in radians.
    float m_pitch = 0.4f;
    /// How far its middle is behind the line from the hub, and how far it is raised above the plane.
    float m_swept = 0.0f;
    float m_raised = 0.0f;
};

/// A set of blades on an axis.
struct BladeSet {
    Part m_part = Part::PROPELLER;
    Junk::Core::Vec3 m_middle{};
    /// The way of the axis, about which they turn with their leading edges first: ahead, to the left or down.
    Junk::Core::Vec3 m_axis{0.0f, 0.0f, 1.0f};
    float m_radius = 1.0f;
    std::size_t m_count = 3;
    std::vector<BladeCut> m_cuts{};
    Dress m_dress = BLADE_BLACK;
    /// The outermost share of the radius in another colour.
    float m_tip = 0.06f;
    Dress m_tipDress = WARNING_YELLOW;
    /// How much the disc that they blur to covers.
    float m_blur = 0.16f;
};

/// Adds the blades, and among the panes of the same part the disc that they blur to.
void addBlades(AircraftDraft& aircraft, const BladeSet& set);

/// An outline on a fuselage, drawn as a dark joint `wide` across, `proud` above it.
void addJoint(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Fuselage& fuselage,
    const Outline& outline,
    float wide = 0.016f,
    float proud = 0.003f);

/// How long the edges of a sheet on `fuselage` are where those of one on a car are `cell` long: the less it bends, the
/// longer.
[[nodiscard]] float cellOn(const Fuselage& fuselage, float cell);

/// Something flat within `outline` on a fuselage, `proud` above it.
void addPatch(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Fuselage& fuselage,
    const Outline& outline,
    Dress dress,
    float proud = 0.004f);

/// A rounded pane on a fuselage around the place `middle`, as `Fuselage::corner` has it, with as few triangles as it
/// takes.
void addWindow(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Fuselage& fuselage,
    const Corner& middle,
    float halfWide,
    float halfHigh,
    Dress dress,
    float proud = 0.005f);

/// A small round lamp of the radius `radius` that looks along `way`.
void addSignal(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Junk::Core::Vec3& at,
    const Junk::Core::Vec3& way,
    float radius,
    Signal kind);

/// A blade aerial that stands on the skin at `foot`, `high` along `way`.
void addAerial(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Junk::Core::Vec3& foot,
    const Junk::Core::Vec3& way,
    float high,
    Dress dress = own(0xD8DADC));

/// What a pilot looks at: a board with screens and dials under a hood, `halfWide` to each side of `middle`, leaning
/// back by `lean`.
struct BoardPlan {
    Junk::Core::Vec3 m_middle{};
    float m_halfWide = 0.4f;
    float m_halfHigh = 0.18f;
    float m_lean = 0.25f;
    std::size_t m_screens = 2;
    float m_hood = 0.12f;
};
void addBoard(AircraftDraft& aircraft, MeshDraft& draft, const BoardPlan& plan);

/// A stick with a grip that a pilot steers with, from the floor or a console at `foot` to `top`.
void addStick(AircraftDraft& aircraft, MeshDraft& draft, const Junk::Core::Vec3& foot, const Junk::Core::Vec3& top);

/// Two pedals ahead of a pilot at `middle`.
void addPedals(AircraftDraft& aircraft, MeshDraft& draft, const Junk::Core::Vec3& middle);

}  // namespace MakersDozen::Vehicles
