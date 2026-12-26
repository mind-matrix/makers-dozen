#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ClothMotion.h"
#include "MakersDozen/Creator/RefinedSurface.h"

namespace MakersDozen::Creator {

/// What a garment is worn over: the skin and the clothes under it, which it must lie clear of.
class ClothLayers final {
public:
    /// How far away cloth still counts as near a layer, in metres.
    static constexpr float NEAR = 0.032f;

    /// What a point of cloth lies over.
    struct Footing {
        /// How far the point is outside of the layers, `NEAR` where none is near.
        float m_height = NEAR;
        /// The nearest point of the layers, counted through all of them in the order they were added.
        std::optional<std::size_t> m_point{};
    };

    /// Adds a surface that everything put on later lies outside of.
    void add(const SurfaceShape& shape);

    /// What `point`, on a surface that faces along `normal`, lies over.
    [[nodiscard]] Footing footing(const Junk::Core::Vec3& point, const Junk::Core::Vec3& normal) const;

    /// Moves the points of `cloth`, whose triangles are `corners`, at least `clearance` metres outside of the layers,
    /// and draws their neighbours along so that no bump shows. `facing` holds the way out of the cloth at each point,
    /// also on its inside. The normals of `cloth` need shading afterwards. Returns what each point then lies over.
    std::vector<Footing> clear(
        SurfaceShape& cloth,
        std::span<const Junk::Core::Vec3> facing,
        std::span<const std::uint32_t> corners,
        float clearance) const;

    /// The limb from `from` to `to`, as thick as the front of the layers around it, which faces along z.
    [[nodiscard]] ClothLimb limb(const Junk::Core::Vec3& from, const Junk::Core::Vec3& to) const;

private:
    /// The point of the layers nearest to `point`, among those that face the way of `normal`. A `guess` near it makes
    /// the search shorter.
    [[nodiscard]] std::optional<std::size_t>
    nearest(const Junk::Core::Vec3& point, const Junk::Core::Vec3& normal, std::optional<std::size_t> guess) const;
    void sortIntoCells();

    std::vector<Junk::Core::Vec3> m_points;
    std::vector<Junk::Core::Vec3> m_normals;
    std::vector<std::uint32_t> m_cellStarts;
    std::vector<std::uint32_t> m_cellPoints;
    Junk::Core::Vec3 m_least{};
    std::array<int, 3> m_size{};
};

}  // namespace MakersDozen::Creator
