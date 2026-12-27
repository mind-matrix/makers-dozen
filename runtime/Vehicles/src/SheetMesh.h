#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::Vehicles {

/// A point of a surface.
struct SheetPoint {
    Junk::Core::Vec3 m_position{};
    Junk::Core::Vec3 m_normal{0.0f, 1.0f, 0.0f};
    /// Where on its part the point is, for patterns that shaders draw.
    Junk::Core::Vec2 m_place{};
    /// How much of the light from all around reaches it, from 0 to 1.
    float m_shade = 1.0f;
};

/// The sides of a sheet: along its first and last row, then along its first and last column.
enum class SheetSide : std::uint32_t {
    FIRST_ROW,
    LAST_ROW,
    FIRST_COLUMN,
    LAST_COLUMN,
};

/// A piece of surface as a grid of points.
class Sheet final {
public:
    using Surface = std::function<SheetPoint(float, float)>;

    /// Samples `surface` at every pair of `columns` and `rows`, at least 2 of each.
    Sheet(std::span<const float> columns, std::span<const float> rows, const Surface& surface);

    [[nodiscard]] std::size_t columnCount() const noexcept;
    [[nodiscard]] std::size_t rowCount() const noexcept;
    [[nodiscard]] const SheetPoint& at(std::size_t column, std::size_t row) const noexcept;
    [[nodiscard]] SheetPoint& at(std::size_t column, std::size_t row) noexcept;

    /// The points along a side, and the directions that point away from the sheet there, along its surface.
    struct Border {
        std::vector<SheetPoint> m_points{};
        std::vector<Junk::Core::Vec3> m_outward{};
    };

    [[nodiscard]] Border border(SheetSide side) const;

    /// Draws the points of `side` back by `distance` along the surface.
    void drawBack(SheetSide side, float distance);

    /// Moves every point by `distance` along its normal.
    void lift(float distance) noexcept;

    /// The same surface seen from behind.
    [[nodiscard]] Sheet turned() const;

    void setShade(float shade) noexcept;

private:
    std::size_t m_columns = 0;
    std::size_t m_rows = 0;
    std::vector<SheetPoint> m_points;
};

/// `count` + 1 numbers evenly from `first` to `last`.
[[nodiscard]] std::vector<float> evenly(float first, float last, std::size_t count);

/// The surface between four curves, each over 0 to 1: `top` and `bottom` run from `left` to `right`, which run from
/// `top` to `bottom`. After Coons.
[[nodiscard]] std::function<Junk::Core::Vec3(float, float)> between(
    std::function<Junk::Core::Vec3(float)> top,
    std::function<Junk::Core::Vec3(float)> bottom,
    std::function<Junk::Core::Vec3(float)> left,
    std::function<Junk::Core::Vec3(float)> right);

}  // namespace MakersDozen::Vehicles
