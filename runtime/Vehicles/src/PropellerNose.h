#pragma once

#include "AircraftParts.h"

namespace MakersDozen::Vehicles {

/// The engine at the front of a fuselage or a pod, behind its propeller.
struct NosePlan {
    /// The middle of the propeller.
    Junk::Core::Vec3 m_hub{};
    /// Half as wide as what is behind it, and how far behind the propeller that begins.
    float m_radius = 0.58f;
    float m_length = 1.10f;
    /// Whether the exhaust comes out at the left, at the right or at both sides.
    bool m_hasLeft = true;
    bool m_hasRight = true;
};

/// Adds the engine of the recipe: nine cylinders in a round cowl, or a slender turbine.
void addPropellerNose(AircraftDraft& aircraft, MeshDraft& draft, const NosePlan& plan);

/// Adds the propeller that belongs to it, `radius` wide.
void addNosePropeller(AircraftDraft& aircraft, Part part, const Junk::Core::Vec3& hub, float radius);

/// A strut with the outline of a drop, `chord` deep and `thick` across, between `from` and `to`.
void addStrut(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Junk::Core::Vec3& from,
    const Junk::Core::Vec3& to,
    float chord,
    float thick,
    Dress dress);

}  // namespace MakersDozen::Vehicles
