#pragma once

#include <array>
#include <cstddef>

#include "Junk/Core/Transform.h"

namespace MakersDozen::Water {

/// The room inside a hull, which no water is drawn in: how wide it is at evenly spaced places along the hull and at
/// evenly spaced heights, in the space of the hull.
struct HullOpening {
    static constexpr std::size_t PLACES = 16;
    static constexpr std::size_t HEIGHTS = 8;

    /// Takes the space of the hull to the world.
    Junk::Core::Transform m_place{};
    /// Where the first and the last place are along z, and the first and the last height along y.
    float m_rear = -1.0f;
    float m_front = 1.0f;
    float m_bottom = 0.0f;
    float m_top = 1.0f;
    /// Half the width in metres, the heights of a place next to each other. Beyond the ends of the room it is below 0,
    /// so that it is 0 where the room ends between two places.
    std::array<std::array<float, HEIGHTS>, PLACES> m_halfWidths{};
};

}  // namespace MakersDozen::Water
