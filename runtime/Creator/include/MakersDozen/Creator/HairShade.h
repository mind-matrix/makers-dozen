#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Strands.h"

namespace MakersDozen::Creator {

/// How thick hair is around a head, sampled on a grid, so hair and skin can be shaded by the hair over them.
class HairShade final {
public:
    HairShade() = default;

    /// Measures `strands`.
    explicit HairShade(const Strands& strands);

    /// The share of the surroundings that `point` sees through the hair on the side `outward` faces, from 0 to 1.
    [[nodiscard]] float seen(const Junk::Core::Vec3& point, const Junk::Core::Vec3& outward) const;

    /// How much hair runs through the few millimetres around `point`: its area per volume, per metre.
    [[nodiscard]] float thickness(const Junk::Core::Vec3& point) const;

private:
    Junk::Core::Vec3 m_least{};
    std::array<int, 3> m_size{};
    std::vector<float> m_thickness;
};

}  // namespace MakersDozen::Creator
