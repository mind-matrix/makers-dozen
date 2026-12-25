#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"

namespace MakersDozen::Creator {

/// Lays the pattern of a garment out evenly on whoever wears it.
///
/// Cloth is bound to the skin beneath it, and from one body to the next skin slides along itself, so what is drawn on
/// the cloth would be torn. This moves the drawing along the cloth and leaves the cloth where it is. The rims of its
/// panels only slide along themselves, so nothing shows from beyond them. Immutable.
class PatternFit final {
public:
    /// Reads the arrays `patternVertices`, `patternPlaces`, `patternBeside`, `patternHolds`, `patternWays`,
    /// `patternLeans` and `renderPattern` of `file` for a cage of `cageSize` vertices and `renderSize` render vertices.
    /// Returns `std::nullopt` when they disagree or name points that do not exist.
    [[nodiscard]] static std::optional<PatternFit>
    create(const ArrayFile& file, std::size_t cageSize, std::size_t renderSize);

    /// The texture coordinates of each render vertex when the cloth's cage is `cage`. Precondition: `cage` has the size
    /// given to `create`.
    [[nodiscard]] std::vector<Junk::Core::Vec2> lay(std::span<const Junk::Core::Vec3> cage) const;

private:
    static constexpr std::size_t BESIDE = 4;

    enum class Hold : std::uint8_t {
        FREE,
        SLIDES,
        FIXED,
        COUNT,
    };

    struct Point {
        std::uint16_t m_vertex = 0;
        Hold m_hold = Hold::FREE;
        /// The points next to it in the order they lie around it, the last one again in place of those it does not
        /// have.
        std::array<std::uint16_t, BESIDE> m_beside{};
        Junk::Core::Vec2 m_place{};
        /// The way its rim runs, when it slides.
        Junk::Core::Vec2 m_way{};
        /// How far it was from the mean that `sharesOf` makes of the points beside it when the pattern was laid out.
        Junk::Core::Vec2 m_lean{};
    };

    PatternFit() = default;
    /// How much each point next to `point` counts on the cloth `cage`: its mean value coordinates (Floater 2003), which
    /// are right however the cloth's threads slant.
    [[nodiscard]] std::array<float, BESIDE> sharesOf(const Point& point, std::span<const Junk::Core::Vec3> cage) const;

    std::vector<Point> m_points;
    std::vector<std::array<std::uint16_t, BESIDE>> m_means;
};

}  // namespace MakersDozen::Creator
