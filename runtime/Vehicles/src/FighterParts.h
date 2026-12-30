#pragma once

#include "AircraftParts.h"

namespace MakersDozen::Vehicles {

/// Closes `fuselage` at `along` with a flat wall that looks along `facing`.
void addEndWall(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Fuselage& fuselage,
    float along,
    const Junk::Core::Vec3& facing,
    Dress dress,
    float proud = 0.0f);

/// Builds `duct` from `rear` to its front, where it is open and leads into the dark `depth` behind.
void addIntake(AircraftDraft& aircraft, MeshDraft& draft, const Fuselage& duct, float rear, float depth, Dress dress);

/// What hangs below the left `wing`, `aside` from the middle of the aircraft: its middle, below the lower side.
[[nodiscard]] Junk::Core::Vec3 belowWing(const Wing& wing, float aside, float chord, float below);

/// The arm that something `below` the wing hangs on, from the place `chord` along the chord.
void addPylon(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Wing& wing,
    float aside,
    std::array<float, 2> chord,
    float below);

/// A tank for more fuel around `middle`, pointed at both ends.
void addTank(AircraftDraft& aircraft, MeshDraft& draft, const Junk::Core::Vec3& middle, float length, float radius);

/// A missile around `middle` with four fins at each end, below or beside the rail that it hangs on.
void addMissile(AircraftDraft& aircraft, MeshDraft& draft, const Junk::Core::Vec3& middle, float length);
void addRail(AircraftDraft& aircraft, MeshDraft& draft, const Junk::Core::Vec3& middle, float length);

/// The hook under the tail that catches a cable, from `front` to `rear`.
void addHook(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Junk::Core::Vec3& front,
    const Junk::Core::Vec3& rear,
    bool isStriped);

/// The fuselage of a fighter: its radome ahead of the station `radome` and its sheets behind it to `rear`, with the
/// cockpit in between.
void addFighterFuselage(AircraftDraft& aircraft, float radome, float rear);

}  // namespace MakersDozen::Vehicles
