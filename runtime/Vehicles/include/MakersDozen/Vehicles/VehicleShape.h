#pragma once

#include <array>
#include <cstddef>

#include "MakersDozen/Vehicles/ShapeMesh.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Vehicles/VehicleRig.h"

namespace MakersDozen::Vehicles {

/// How many levels of detail a vehicle has. Level 0 is the finest.
inline constexpr std::size_t LEVEL_COUNT = 5;

/// How far all but the smallest things of each level of detail are from where the finest one has them, in metres.
inline constexpr std::array<float, LEVEL_COUNT> LEVEL_ERRORS{0.0f, 0.008f, 0.030f, 0.080f, 0.200f};

/// The first level at which all parts but the wheels are one mesh, and the first at which the wheels are part of it.
inline constexpr std::size_t FIRST_WHOLE_LEVEL = 2;
inline constexpr std::size_t FIRST_LEVEL_WITHOUT_WHEELS = 4;

/// One part of a vehicle: what light does not pass, and its panes.
struct ShapePart {
    ShapeMesh m_solid{};
    ShapeMesh m_glass{};
};

/// The surface of a vehicle at one level of detail. The parts are where they are on a vehicle at rest, in the space of
/// its `VehicleFrame`. The wheel and the hub are around their own middles, with their outside towards +x.
struct VehicleShape {
    std::array<ShapePart, PART_COUNT> m_parts{};
    ShapeMesh m_wheel{};
    /// What is behind a wheel and does not turn with it.
    ShapeMesh m_hub{};
    /// How far the middles of two tyres next to each other are from the middle of the pair.
    float m_twinOffset = 0.0f;

    [[nodiscard]] const ShapePart& operator[](Part part) const noexcept {
        return m_parts[static_cast<std::size_t>(part)];
    }

    /// How many triangles a vehicle with this shape and these measures is drawn with.
    [[nodiscard]] std::size_t triangleCount(const VehicleFrame& frame) const noexcept;
};

/// Builds the surface of the vehicle that `recipe` describes, at the level of detail `level`, which is less than
/// `LEVEL_COUNT`. Parts of the game's own are left out.
[[nodiscard]] VehicleShape shapeOf(const VehicleRecipe& recipe, std::size_t level);

/// Where the parts of the vehicle that `recipe` describes turn and what it carries is fixed.
[[nodiscard]] VehicleRig rigOf(const VehicleRecipe& recipe);

}  // namespace MakersDozen::Vehicles
