#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/RefinedSurface.h"

namespace MakersDozen::Creator {

/// What a garment is worn over: the skin and the clothes under it, which it must lie clear of.
class ClothLayers final {
public:
    /// Adds a surface that everything put on later lies outside of.
    void add(const SurfaceShape& shape);

    /// Moves the points of `cloth`, whose triangles are `corners`, at least `clearance` metres outside of the layers,
    /// and draws their neighbours along so that no bump shows. The normals of `cloth` need shading afterwards.
    void clear(SurfaceShape& cloth, std::span<const std::uint32_t> corners, float clearance) const;

private:
    [[nodiscard]] std::optional<std::size_t> nearest(const Junk::Core::Vec3& point, const Junk::Core::Vec3& normal)
        const;
    void sortIntoCells();

    std::vector<Junk::Core::Vec3> m_points;
    std::vector<Junk::Core::Vec3> m_normals;
    std::vector<std::uint32_t> m_cellStarts;
    std::vector<std::uint32_t> m_cellPoints;
    Junk::Core::Vec3 m_least{};
    std::array<int, 3> m_size{};
};

}  // namespace MakersDozen::Creator
