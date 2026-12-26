#pragma once

#include <cstdint>
#include <initializer_list>
#include <optional>

#include "MakersDozen/Creator/ArrayFile.h"

namespace MakersDozen::Creator {

/// Where clothes lie over each other, from the skin outwards. A garment may also lie anywhere in between.
enum class ClothLayer : std::uint8_t {
    /// Socks, tights and gloves that sleeves go over.
    SKIN = 10,
    SHOES = 20,
    BOTTOM = 30,
    TOP = 40,
    OUTER = 50,
    /// What goes over jackets, such as a vest or gauntlets.
    OVER = 60,
};

/// How far a garment may lie from one of the layers of `ClothLayer` and still count as part of it.
inline constexpr int LAYER_REACH = 5;

/// The parts of the body that clothes cover.
enum class BodyPart : std::uint8_t {
    HEAD,
    NECK,
    CHEST,
    WAIST,
    HIPS,
    UPPER_ARMS,
    FOREARMS,
    HANDS,
    THIGHS,
    SHINS,
    FEET,
    COUNT,
};

/// Some of the parts of the body.
class BodyParts final {
public:
    constexpr BodyParts() noexcept = default;
    constexpr BodyParts(std::initializer_list<BodyPart> parts) noexcept {
        for (const BodyPart part : parts) {
            m_bits |= bitOf(part);
        }
    }
    /// The parts whose bits, counted in the order of `BodyPart`, are set in `bits`.
    explicit constexpr BodyParts(std::uint16_t bits) noexcept : m_bits(bits) {
    }

    [[nodiscard]] constexpr bool has(BodyPart part) const noexcept {
        return (m_bits & bitOf(part)) != 0;
    }
    [[nodiscard]] constexpr bool shares(BodyParts other) const noexcept {
        return (m_bits & other.m_bits) != 0;
    }

    friend constexpr bool operator==(BodyParts, BodyParts) noexcept = default;

private:
    [[nodiscard]] static constexpr std::uint16_t bitOf(BodyPart part) noexcept {
        return static_cast<std::uint16_t>(1u << static_cast<unsigned>(part));
    }

    std::uint16_t m_bits = 0;
};

/// How a garment is worn together with others.
struct GarmentWear {
    /// As `ClothLayer`: the higher, the further out.
    std::uint8_t m_layer = static_cast<std::uint8_t>(ClothLayer::TOP);
    BodyParts m_parts{};
    /// Whether what lies under it is tucked into it instead of pushing it outwards, as trousers into high boots.
    bool m_tucksIn = false;
    /// How far outside of the clothes under it it lies at least, in metres.
    float m_clearance = 0.002f;
    /// How far it stands off the shoulders, in metres; 0 when it does not lie on them.
    float m_onShoulders = 0.0f;
    /// How many triangles of skin inwards from its edges can be seen past them.
    std::uint8_t m_openRings = 3;

    /// Whether it counts as part of `layer`.
    [[nodiscard]] constexpr bool isIn(ClothLayer layer) const noexcept {
        const int away = int{m_layer} - static_cast<int>(layer);
        return away >= -LAYER_REACH && away < LAYER_REACH;
    }
    /// Whether it lies as far out as `layer` or further.
    [[nodiscard]] constexpr bool isFrom(ClothLayer layer) const noexcept {
        return int{m_layer} >= static_cast<int>(layer) - LAYER_REACH;
    }
};

/// How the garment in `file` is worn; `std::nullopt` when it does not say, after logging the reason when what it says
/// makes no sense.
[[nodiscard]] std::optional<GarmentWear> readWear(const ArrayFile& file);

}  // namespace MakersDozen::Creator
