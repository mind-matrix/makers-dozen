#pragma once

#include <cstddef>
#include <functional>
#include <vector>

#include "SheetMesh.h"

namespace MakersDozen::Vehicles {

/// A smooth surface through a grid of points. It faces the way that `cross(across, down)` points, where `across` runs
/// along its rows from column to column and `down` along its columns from row to row.
class Loft final {
public:
    /// Takes the points from `place`, which is asked for every column and row. Their normals do not matter.
    Loft(std::size_t columns, std::size_t rows, const std::function<SheetPoint(std::size_t, std::size_t)>& place);

    [[nodiscard]] Sheet whole() const;

    /// The piece from the column `first` to the column `last`. Pieces that meet are smooth across their seam.
    [[nodiscard]] Sheet columns(std::size_t first, std::size_t last) const;

    [[nodiscard]] const SheetPoint& at(std::size_t column, std::size_t row) const noexcept;

private:
    std::size_t m_columns = 0;
    std::size_t m_rows = 0;
    std::vector<SheetPoint> m_points;
};

}  // namespace MakersDozen::Vehicles
