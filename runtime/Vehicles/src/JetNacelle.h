#pragma once

#include "AircraftParts.h"

namespace MakersDozen::Vehicles {

/// A jet engine in its pod.
struct NacellePlan {
    /// The middle of its opening.
    Junk::Core::Vec3 m_lip{};
    /// Half as wide as it is at its thickest, and how long its outer shell is.
    float m_radius = 1.0f;
    float m_length = 4.0f;
};

void addJetNacelle(AircraftDraft& aircraft, MeshDraft& draft, const NacellePlan& plan);

/// The end of the exhaust of a military jet: petals that narrow it, around `middle`, `radius` wide at its front and
/// `length` long.
void addPetalNozzle(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Junk::Core::Vec3& middle,
    float radius,
    float length);

}  // namespace MakersDozen::Vehicles
