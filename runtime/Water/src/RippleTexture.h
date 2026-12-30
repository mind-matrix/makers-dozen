#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace MakersDozen::Water {

/// Small waves on a square that repeats without a seam. A texel holds their slope along x and z, 128 being level, their
/// height, and how soon foam covers the place.
class RippleTexture final {
public:
    using Texel = std::array<std::uint8_t, 4>;

    static constexpr std::size_t SIDE = 128;
    static constexpr std::size_t LEVELS = 8;

    RippleTexture();

    /// The texels of the level `level`, whose sides are `SIDE >> level` long.
    [[nodiscard]] const std::vector<Texel>& level(std::size_t level) const noexcept;

private:
    std::array<std::vector<Texel>, LEVELS> m_levels{};
};

}  // namespace MakersDozen::Water
