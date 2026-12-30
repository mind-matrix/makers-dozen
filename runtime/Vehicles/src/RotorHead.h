#pragma once

#include "AircraftParts.h"

namespace MakersDozen::Vehicles {

/// The head of a rotor above its mast: what turns with the blades and leans with them.
struct RotorHead {
    Junk::Core::Vec3 m_middle{};
    /// How far its arms reach towards the blades.
    float m_reach = 0.6f;
    std::size_t m_blades = 4;
    /// How high the roof is that the mast comes out of, and the radius of the mast.
    float m_roof = 0.0f;
    float m_mast = 0.06f;
    /// Whether a cap covers it.
    bool m_hasCap = true;
};

/// Builds `head` as `Part::ROTOR` and its mast, which stays with the body.
void addRotorHead(AircraftDraft& aircraft, const RotorHead& head);

/// The smaller head of a tail rotor at `middle`, whose shaft comes from `inner`, with `blades` arms that are `reach`
/// long. Turns with the blades.
void addTailHead(
    AircraftDraft& aircraft,
    const Junk::Core::Vec3& middle,
    const Junk::Core::Vec3& inner,
    float reach,
    std::size_t blades);

/// The ring in the fin around the blades of a tail rotor, `deep` to each side of `middle`, with what holds its hub.
void addShroud(AircraftDraft& aircraft, const Junk::Core::Vec3& middle, float radius, float deep, Dress dress);

}  // namespace MakersDozen::Vehicles
