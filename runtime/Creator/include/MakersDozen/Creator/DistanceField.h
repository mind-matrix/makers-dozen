#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Creator {

/// How far a point is from a surface, and which way the surface's outside is.
struct SurfaceDistance {
    /// In metres; negative inside. `FAR_AWAY` outside the field.
    float m_distance = 0.0f;
    Junk::Core::Vec3 m_outward{};
};

/// The distance `DistanceField` gives for points it does not hold.
inline constexpr float FAR_AWAY = 1.0e3f;

/// Tells how far points are from a body's skin, so hair can be kept out of it.
class SkinDistanceInterface {
public:
    virtual ~SkinDistanceInterface() = default;

    /// The distance at `point`, in the coordinates of the body at rest.
    [[nodiscard]] virtual SurfaceDistance at(const Junk::Core::Vec3& point) const = 0;
};

/// A box of grid points: `m_size` of them along x, y and z from `m_least`, `m_spacing` metres apart.
struct GridBox {
    Junk::Core::Vec3 m_least{};
    float m_spacing = 1.0f;
    std::array<int, 3> m_size{};

    /// The number of grid points.
    [[nodiscard]] std::size_t count() const noexcept;
    /// The place of the point `x`, `y`, `z` in an array that holds x fastest and z slowest.
    [[nodiscard]] std::size_t index(int x, int y, int z) const noexcept;
};

/// The distance to a part of a body's surface, sampled on a grid.
class DistanceField final : public SkinDistanceInterface {
public:
    DistanceField() = default;

    /// Samples the distance to the surface with the vertices `positions` and the unit normals `normals`, in the box
    /// from `least` to `most`, every `spacing` metres. Vertices for which `kept` is false are left out.
    DistanceField(
        std::span<const Junk::Core::Vec3> positions,
        std::span<const Junk::Core::Vec3> normals,
        const std::vector<bool>& kept,
        const Junk::Core::Vec3& least,
        const Junk::Core::Vec3& most,
        float spacing);

    /// A field measured before: the distance at every point of `box`.
    DistanceField(const GridBox& box, std::vector<float> distances);

    /// The distance at `point`, between samples by interpolation.
    [[nodiscard]] SurfaceDistance at(const Junk::Core::Vec3& point) const override;

    [[nodiscard]] const GridBox& box() const noexcept;
    /// The distance at every point of `box`.
    [[nodiscard]] std::span<const float> distances() const noexcept;

private:
    /// Gives cells that are clear of the surface and next to each other the same side of it: the one most of them have.
    void settleSides();

    GridBox m_box{};
    std::vector<float> m_distances;
};

}  // namespace MakersDozen::Creator
