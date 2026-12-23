#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/RefinedSurface.h"

namespace MakersDozen::Creator {

/// How far a garment keeps from the skin, in metres.
struct GarmentFit {
    /// The least distance everywhere.
    float m_least = 0.002f;
    /// The least and most distance around the waist, where one garment lies over another.
    float m_leastAtWaist = 0.0f;
    float m_mostAtWaist = 1.0f;
};

/// A piece of clothing bound to the body's cage, so it fits every body. Immutable.
class Garment final {
public:
    /// Reads the arrays of a `garments/*.mdca` file for a cage of `cageSize` vertices and a body surface of
    /// `bodySurfaceSize`. Returns `nullptr`, after logging the reason, when they are incomplete.
    [[nodiscard]] static std::unique_ptr<Garment>
    create(const ArrayFile& file, std::size_t cageSize, std::size_t bodySurfaceSize);

    /// The garment on `body`, kept from the skin as `fit` asks.
    [[nodiscard]] SurfaceShape shape(const BodyShape& body, const GarmentFit& fit) const;

    [[nodiscard]] const RefinedSurface& surface() const noexcept;

    /// Whether the garment hides the body's surface vertex `vertex`.
    [[nodiscard]] bool covers(std::size_t vertex) const noexcept;

private:
    struct Binding {
        std::array<std::uint16_t, 3> m_references{};
        std::array<float, 3> m_weights{};
        Junk::Core::Vec3 m_offset{};
    };

    Garment() = default;

    std::vector<Binding> m_bindings;
    std::array<std::array<std::uint16_t, 2>, 3> m_scaleReferences{};
    std::array<float, 3> m_scaleLengths{};
    std::unique_ptr<RefinedSurface> m_surface;
    std::vector<std::uint8_t> m_covered;
};

}  // namespace MakersDozen::Creator
