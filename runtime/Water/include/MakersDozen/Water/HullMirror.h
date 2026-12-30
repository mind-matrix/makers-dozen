#pragma once

#include <array>
#include <cstddef>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::Water {

/// A piece of cloth or a board that the water mirrors, with three corners.
struct MirroredSail {
    std::array<Junk::Core::Vec3, 3> m_corners{};
    /// Linear.
    Junk::Core::Vec3 m_colour{};
};

/// What the water mirrors of a boat: a hull with an oval outline and upright sides, and its sails.
struct HullMirror {
    static constexpr std::size_t SAILS = 2;

    /// Takes the space of the hull to the world.
    Junk::Core::Transform m_place{};
    /// Where the hull ends along z.
    float m_rear = -1.0f;
    float m_front = 1.0f;
    float m_halfWidth = 0.5f;
    /// How far above the space's middle its sides end.
    float m_top = 0.5f;
    /// Linear.
    Junk::Core::Vec3 m_colour{};
    /// In the space of the hull. One without a colour is not there.
    std::array<MirroredSail, SAILS> m_sails{};
};

}  // namespace MakersDozen::Water
