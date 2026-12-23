#pragma once

#include <array>
#include <limits>
#include <span>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Creator {

/// Where the legs of trousers end around the ankles, to tell what of a shoe they hide.
class Hems final {
public:
    /// Measures the points of `trousers` around `ankles`, left then right, all at rest. Trousers that end far above the
    /// ankles hide nothing.
    Hems(std::span<const Junk::Core::Vec3> trousers, const std::array<Junk::Core::Vec3, 2>& ankles);

    /// Whether `point` lies in a leg of the trousers.
    [[nodiscard]] bool hides(const Junk::Core::Vec3& point) const;

    /// How much a point of a foot counts as lying under the trousers: 1 from the lowest end of their leg upwards,
    /// falling to 0 over the `reach` metres under it. It is the same for all points at a height, so they keep their
    /// order.
    [[nodiscard]] float cover(const Junk::Core::Vec3& point, float reach) const;

private:
    static constexpr std::size_t DIRECTIONS = 24;

    /// The end of a leg in one direction from the ankle.
    struct End {
        float m_height = std::numeric_limits<float>::max();
        float m_radius = 0.0f;
    };

    [[nodiscard]] std::size_t sideOf(const Junk::Core::Vec3& point) const;
    [[nodiscard]] std::size_t directionOf(std::size_t side, const Junk::Core::Vec3& point) const;
    [[nodiscard]] float radiusOf(std::size_t side, const Junk::Core::Vec3& point) const;

    std::array<Junk::Core::Vec3, 2> m_ankles{};
    std::array<std::array<End, DIRECTIONS>, 2> m_ends{};
};

}  // namespace MakersDozen::Creator
