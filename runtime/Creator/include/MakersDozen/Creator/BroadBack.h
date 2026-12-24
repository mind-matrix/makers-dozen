#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"

namespace MakersDozen::Creator {

/// Hangs the back of a top from the broad shape of the back it is on. Bound to the skin right under it, cloth would
/// stand out from every back that is less hollow than the one the top was draped on.
/// `training/creator_export/broad_back.py` picks what hangs from where. Immutable.
class BroadBack final {
public:
    /// Reads the arrays of a `garments/*.mdca` file with `garmentSize` vertices for a cage of `cageSize`. Returns
    /// `nullptr` when it has none, or, after logging the reason, when they are incomplete.
    [[nodiscard]] static std::unique_ptr<BroadBack>
    create(const ArrayFile& file, std::size_t cageSize, std::size_t garmentSize);

    /// Moves the vertices of `garment` that hang, on a body with `cage`. `scale` is how much larger the garment is than
    /// on the body it was draped on.
    void hang(
        std::span<const Junk::Core::Vec3> cage,
        const Junk::Core::Vec3& scale,
        std::span<Junk::Core::Vec3> garment) const;

private:
    static constexpr std::size_t SPOTS = 4;

    /// A vertex that goes `m_hold` of the way to its offset off the mean of its spots.
    struct Hung {
        std::array<std::uint8_t, SPOTS> m_spots{};
        std::array<float, SPOTS> m_shares{};
        Junk::Core::Vec3 m_offset{};
        float m_hold = 0.0f;
        std::uint16_t m_vertex = 0;
    };

    BroadBack() = default;

    std::vector<std::uint16_t> m_references;
    /// For every spot, the share of each reference in it.
    std::vector<float> m_referenceShares;
    std::vector<Hung> m_hung;
};

}  // namespace MakersDozen::Creator
