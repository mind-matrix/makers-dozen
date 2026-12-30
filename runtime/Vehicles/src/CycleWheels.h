#pragma once

#include "CycleParts.h"

namespace MakersDozen::Vehicles {

/// A wheel of a two-wheeler around its own middle, its left side towards +x, with its brake discs and, for a rear one,
/// what its chain runs on.
[[nodiscard]] MeshDraft cycleWheelOf(const CycleDraft& cycle, bool isFront);

/// A wheel of a quad bike, with lugs on its tyre where the recipe wants one for soft ground.
[[nodiscard]] MeshDraft quadWheelOf(const CycleDraft& cycle, bool isFront);

/// A toothed wheel for a chain around `middle`, `half` thick to each side. A large one has openings that start `seat`
/// of its radius away from the middle.
void addSprocket(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const Junk::Core::Vec3& middle,
    float radius,
    float half,
    Dress dress,
    float seat);

/// Whether the brakes of a bicycle press on its rims, rather than on discs.
[[nodiscard]] bool hasRimBrakes(const VehicleRecipe& recipe) noexcept;

/// How far the brake discs of the front wheel are from its middle.
[[nodiscard]] float discPlace(const VehicleFrame& frame) noexcept;

/// How far to the left the chain of a two-wheeler runs, and the radii of what it runs on.
struct ChainPlan {
    float m_across = 0.09f;
    float m_frontRadius = 0.035f;
    float m_rearRadius = 0.10f;
};

[[nodiscard]] ChainPlan chainOf(const VehicleFrame& frame) noexcept;

}  // namespace MakersDozen::Vehicles
