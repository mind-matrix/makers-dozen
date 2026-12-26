#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Creator {

/// A number for every direction from a point, held for a grid of them and blended in between.
class DirectionMap final {
public:
    /// Rows from straight down to straight up; columns from +Z towards +X, all the way around.
    static constexpr std::size_t ROWS = 36;
    static constexpr std::size_t COLUMNS = 72;
    static constexpr std::size_t CELLS = ROWS * COLUMNS;

    /// Holds `values`, row after row. Precondition: there are `CELLS` of them.
    explicit DirectionMap(std::vector<float> values);

    /// Which of the cells the direction `way`, of any length, falls into.
    [[nodiscard]] static std::size_t cellOf(const Junk::Core::Vec3& way);

    /// The cells whose numbers are blended for the direction `way`, of any length; next to a pole some are the same.
    [[nodiscard]] static std::array<std::size_t, 4> cellsAround(const Junk::Core::Vec3& way);

    /// The number for the direction `way`, of any length.
    [[nodiscard]] float at(const Junk::Core::Vec3& way) const;

private:
    std::vector<float> m_values;
};

}  // namespace MakersDozen::Creator
