#pragma once

#include <cstddef>
#include <initializer_list>
#include <span>
#include <vector>

#include "BoatPlan.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Vehicles/VehicleRig.h"
#include "MeshDraft.h"
#include "ShapeDraft.h"
#include "SmallParts.h"

namespace MakersDozen::Vehicles {

[[nodiscard]] constexpr Dress wood(Wood kind) noexcept {
    return {Finish::WOOD, static_cast<std::uint32_t>(kind)};
}

/// Plastic, rope or cloth of the colour `colour`, 0xRRGGBB.
[[nodiscard]] constexpr Dress own(std::uint32_t colour) noexcept {
    return {Finish::OWN, 0, colour};
}

/// The white of the inside of a boat made of glass fibre.
inline constexpr Dress GEL_COAT = own(0xDCDCD6);
inline constexpr Dress ROPE = own(0xCFC6AE);

/// A boat while it is being built.
struct BoatDraft {
    const VehicleRecipe& m_recipe;
    const BoatPlan& m_plan;
    const ShapeDetail& m_detail;
    ShapeDraft m_parts{};

    [[nodiscard]] MeshDraft& operator[](Part part) noexcept {
        return m_parts[part].m_solid;
    }

    /// How many pieces a curve gets that has `finest` at the finest level, and at least `least`.
    [[nodiscard]] std::size_t pieces(std::size_t finest, std::size_t least = 3) const noexcept {
        return m_detail.pieces(finest, least);
    }

    /// The point of the sheer `place` ahead of the middle of the boat, `inwards` from it and `above` it.
    [[nodiscard]] Junk::Core::Vec3 sheer(float place, float inwards = 0.0f, float above = 0.0f) const;
};

/// Runs `profile` along `line`: its corners are how far to the left of the line they are, seen along it, and how far
/// above it, anticlockwise.
void addMoulding(
    MeshDraft& draft,
    std::span<const Junk::Core::Vec3> line,
    std::span<const Junk::Core::Vec2> profile,
    Dress dress,
    float shade = 1.0f);

/// The points of the sheer from the share `first` of the hull to `last`, `inwards` from it and `above` it.
[[nodiscard]] std::vector<Junk::Core::Vec3>
alongSheer(const BoatDraft& boat, float first, float last, std::size_t count, float inwards, float above);

/// `line` along the left side up to the bow, then back along the right one.
[[nodiscard]] std::vector<Junk::Core::Vec3> aroundBow(std::vector<Junk::Core::Vec3> line);

/// The upright sides of a box, seen from outside, between `top` at the height `high` and `foot` at the height `low`,
/// which has as many corners.
void addSkirt(MeshDraft& draft, const Outline& top, float high, const Outline& foot, float low, Dress dress);

/// A pad with rounded edges.
void addCushion(
    BoatDraft& boat,
    const Junk::Core::Vec3& middle,
    const Junk::Core::Vec3& half,
    const Junk::Core::Quat& turn = {},
    Dress dress = {Finish::SEAT});

/// A tube of polished steel through `points`, with a round foot at each of its ends.
void addRail(BoatDraft& boat, MeshDraft& draft, std::initializer_list<Junk::Core::Vec3> points, float radius = 0.0125f);

/// Two horns on a foot, to tie a rope to.
void addCleat(BoatDraft& boat, MeshDraft& draft, const Junk::Core::Vec3& at, float size = 1.0f);

/// A coil of rope that lies flat.
void addCoil(BoatDraft& boat, MeshDraft& draft, const Junk::Core::Vec3& at, float radius, Dress dress = ROPE);

/// A deck between the two sheers with what is left out by `holes`, each to the left and ahead.
void addDeck(BoatDraft& boat, MeshDraft& draft, float first, float last, std::span<const Outline> holes, Dress dress);

/// The line around `hole` on such a deck; its last point is its first one.
[[nodiscard]] std::vector<Junk::Core::Vec3> rimOf(const BoatDraft& boat, const Outline& hole);

/// A cockpit whose wall goes down from a deck around `hole` to a level floor at the height `floor`, all of it inside of
/// the hull.
void addCockpit(BoatDraft& boat, MeshDraft& draft, const Outline& hole, float floor, Dress wall, Dress bottom);

/// A level floor within `outline`.
void addFloor(BoatDraft& boat, MeshDraft& draft, const Outline& outline, float height, Dress dress);

/// The outboard motor with its bracket on the stern.
void addOutboard(BoatDraft& boat);

/// A propeller with three blades around the boat's long axis at `middle`.
void addPropeller(BoatDraft& boat, const Junk::Core::Vec3& middle, float radius);

/// A steering wheel at the plan's helm.
void addHelm(BoatDraft& boat, float radius, Dress dress);

/// Lamps that every boat with an engine carries at night: red on the left of the bow and green on the right.
void addSideLights(BoatDraft& boat, MeshDraft& draft, const Junk::Core::Vec3& at);

}  // namespace MakersDozen::Vehicles
