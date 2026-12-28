#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::Vehicles {

/// What a surface of a vehicle is made of. The look of a vehicle says how each one takes the light.
enum class Finish : std::uint32_t {
    PAINT,
    /// Black plastic.
    TRIM,
    /// Strips that are bright metal or black, as the recipe says.
    BRIGHT,
    STEEL,
    RUBBER,
    RIM,
    DISC,
    CALIPER,
    /// Bars or a net over a dark opening.
    GRILLE,
    HEAD_LAMP,
    TAIL_LAMP,
    INDICATOR,
    REVERSE_LAMP,
    WORK_LAMP,
    BEACON,
    PLATE,
    MIRROR,
    UNDERBODY,
    ENGINE,
    SEAT,
    CABIN,
    /// The instruments.
    SCREEN,
    /// The box of a lorry.
    CARGO,
    /// Panes that nothing is seen through, such as those of a far vehicle.
    DARK_GLASS,
    GLASS,
    /// What a part of the game's own brings, each vertex with its colour.
    OWN,
    COUNT,
};

inline constexpr std::size_t FINISH_COUNT = static_cast<std::size_t>(Finish::COUNT);

struct ShapeVertex {
    Junk::Core::Vec3 m_position{};
    Junk::Core::Vec3 m_normal{0.0f, 1.0f, 0.0f};
    /// Where on its part the vertex is: in metres on grilles and tyres, from -1 to 1 on lamps and from 0 to 1 on
    /// plates, screens and panes.
    Junk::Core::Vec2 m_place{};
    Finish m_finish = Finish::PAINT;
    /// Which of its patterns a finish shows, such as the one of a `HeadLamps`.
    std::uint32_t m_pattern = 0;
    /// How much of the light from all around reaches it, from 0 to 1.
    float m_shade = 1.0f;
    /// The colour of `Finish::OWN` as 0xRRGGBB, encoded as sRGB.
    std::uint32_t m_colour = 0xFFFFFF;
};

/// Triangles, wound counter-clockwise seen from outside.
struct ShapeMesh {
    std::vector<ShapeVertex> m_vertices{};
    std::vector<std::uint32_t> m_indices{};

    [[nodiscard]] std::size_t triangleCount() const noexcept {
        return m_indices.size() / 3;
    }
};

}  // namespace MakersDozen::Vehicles
