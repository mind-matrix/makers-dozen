#pragma once

#include <array>
#include <cstddef>
#include <initializer_list>
#include <span>

namespace MakersDozen::Vehicles {

/// A smooth curve through a few points that never overshoots them: it rises only where the points rise. Before its
/// first and after its last point it goes on straight. After Fritsch and Carlson, "Monotone Piecewise Cubic
/// Interpolation".
class Curve final {
public:
    struct Knot {
        float m_at = 0.0f;
        float m_value = 0.0f;
    };

    static constexpr std::size_t MOST_KNOTS = 16;

    /// The constant 0.
    Curve() = default;

    /// Through `knots`, 1 to `MOST_KNOTS` of them, in rising order of `m_at`. A knot closer than a millimetre to the
    /// one before it is left out.
    Curve(std::initializer_list<Knot> knots);
    explicit Curve(std::span<const Knot> knots);

    [[nodiscard]] float at(float where) const noexcept;

    /// The mean of the curve up to `reach` away from `where`, which counts less the further away it is. It bends
    /// evenly, as polished paint needs, but keeps away from knots at a bend.
    [[nodiscard]] float softAt(float where, float reach) const noexcept;

private:
    void chooseSlopes() noexcept;

    std::array<Knot, MOST_KNOTS> m_knots{};
    std::array<float, MOST_KNOTS> m_slopes{};
    std::size_t m_count = 0;
};

}  // namespace MakersDozen::Vehicles
