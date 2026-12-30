#pragma once

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MeshDraft.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// An engine by itself, and where the rest of the bay is connected to it.
///
/// Its crankshaft runs along z through the origin, with its belts at the end ahead and its gearbox behind. y points up,
/// and the exhaust of an engine with one row of cylinders is at its left.
struct EngineMake {
    MeshDraft m_mesh{};
    /// Where its air comes in, and which way the hose there points.
    Junk::Core::Vec3 m_intake{};
    Junk::Core::Vec3 m_intakeWay{};
    /// Where the hoses of its radiator begin: the hot one and the cold one.
    Junk::Core::Vec3 m_coolantOut{};
    Junk::Core::Vec3 m_coolantIn{};
    /// Where its mount is bolted on, at the end with the belts.
    Junk::Core::Vec3 m_mount{};
};

/// Whether the crankshaft of `engine` runs across the vehicle.
[[nodiscard]] constexpr bool isAcross(Engine engine) noexcept {
    return engine == Engine::COVERED_FOUR || engine == Engine::OPEN_FOUR;
}

/// How much room an engine takes from the origin of its `EngineMake`: to its left and right, up, down, ahead and
/// behind,
/// without the part of its gearbox that is beneath the cabin.
struct EngineSize {
    float m_left = 0.3f;
    float m_right = 0.3f;
    float m_up = 0.4f;
    float m_down = 0.245f;
    float m_ahead = 0.3f;
    float m_behind = 0.3f;
};

[[nodiscard]] EngineSize sizeOf(Engine engine) noexcept;

[[nodiscard]] EngineMake engineOf(Engine engine, const ShapeDetail& detail);

}  // namespace MakersDozen::Vehicles
