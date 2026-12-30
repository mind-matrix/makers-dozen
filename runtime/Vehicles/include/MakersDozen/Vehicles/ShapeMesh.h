#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::Vehicles {

/// What a surface of a vehicle is made of. The look of a vehicle says how each one takes the light.
enum class Finish : std::uint32_t {
    /// Its patterns are those of the sheets on an aircraft: 0 for none, 1 for large ones and 2 for small ones. They are
    /// also those of `OWN`.
    PAINT,
    /// Black plastic.
    TRIM,
    /// Strips that are bright metal or black, as the recipe says.
    BRIGHT,
    /// Bare and painted metal, by `Metal`.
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
    /// The box of a lorry, and what has the second colour on any livery, such as the stripes of a quad bike.
    CARGO,
    /// Panes that nothing is seen through, such as those of a far vehicle.
    DARK_GLASS,
    GLASS,
    /// Plastic and cloth of any colour, each vertex with its own. On a pane it is a film that covers as much as its
    /// shade says.
    OWN,
    /// Planks under varnish or oil, by `Wood`. `ShapeVertex::m_place` is how far along them a vertex is, and how far
    /// across, in metres.
    WOOD,
    /// Cloth that light shines through. `ShapeVertex::m_place` is how far back on a sail a vertex is, and how high,
    /// from 0 to 1.
    SAIL,
    COUNT,
};

inline constexpr std::size_t FINISH_COUNT = static_cast<std::size_t>(Finish::COUNT);

/// The patterns of `Finish::STEEL`.
enum class Metal : std::uint32_t {
    STEEL,
    ALUMINIUM,
    /// Anodised in gold.
    GOLD,
    /// Under black paint.
    BLACK,
    /// Coloured by heat, as the pipes of an exhaust are.
    SCORCHED,
    /// The links of a chain; `ShapeVertex::m_place` is how far along it a vertex is, in metres, and from -1 to 1 across
    /// it.
    CHAIN,
    /// A disc with holes in it, around the middle of its wheel.
    DRILLED,
    /// Aluminium as it comes out of the mould.
    CAST,
    COUNT,
};

/// The patterns of `Finish::BEACON`: lamps that others see a vehicle by.
enum class Signal : std::uint32_t {
    /// Blue ones that flash, at the right and at the left.
    BLUE_RIGHT,
    BLUE_LEFT,
    /// Those that flash on aircraft.
    RED_FLASH,
    WHITE_FLASH,
    /// Those that shine all night: at the left, at the right and at the tail.
    RED,
    GREEN,
    WHITE,
    /// What an aircraft lights its way with.
    LANDING,
};

/// The patterns of `Finish::DARK_GLASS`.
enum class Pane : std::uint32_t {
    DARK,
    /// The window of a cabin whose lights are on together with the head lamps.
    LIT,
};

/// The patterns of `Finish::WOOD`.
enum class Wood : std::uint32_t {
    /// Dark and red.
    MAHOGANY,
    /// Light and yellow.
    SPRUCE,
    /// Narrow grey-brown planks with black joints.
    TEAK,
    /// Wide worn boards with gaps between them.
    BOARDS,
    COUNT,
};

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
