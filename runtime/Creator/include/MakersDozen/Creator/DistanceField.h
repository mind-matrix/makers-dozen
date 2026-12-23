#pragma once

#include <array>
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

/// The distance to a part of a body's surface, sampled on a grid, so hair can be kept out of the body.
class DistanceField final {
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

    /// The distance at `point`, between samples by interpolation.
    [[nodiscard]] SurfaceDistance at(const Junk::Core::Vec3& point) const;

private:
    [[nodiscard]] std::size_t index(int x, int y, int z) const;

    Junk::Core::Vec3 m_least{};
    float m_spacing = 1.0f;
    std::array<int, 3> m_size{};
    std::vector<float> m_distances;
};

}  // namespace MakersDozen::Creator
