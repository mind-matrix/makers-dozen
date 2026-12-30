#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "Junk/Core/Vec4.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/CharacterRecipe.h"

namespace MakersDozen::Creator {

/// The most veins that can be numbered, 0 standing for none.
inline constexpr std::size_t MOST_VEINS = 256;

/// What a character's veins are painted from, laid out as the uniforms of `VeinCanvas.slang`.
struct VeinPaint {
    /// By the number of a vein, x: its width in the first drawing in metres, 0 where the character has none like that.
    /// y: how full veins have to be for it to show, from 0 to 1. zw: the same for the second drawing.
    std::array<Junk::Core::Vec4, MOST_VEINS> m_veins{};

    friend bool operator==(const VeinPaint&, const VeinPaint&) = default;
};

/// The veins people have under the skin, of which no two have the same: the drawings `skin_veins_0.png` and
/// `skin_veins_1.png` hold every vein twice, and a recipe picks which one each limb has, how the veins meet in the
/// crook of the arm, how wide each is and how readily it shows.
class VeinNetwork final {
public:
    /// The parts of the body veins are listed by, in the order of `PARTS` in `training/creator_export/veins.py`.
    enum class Part : std::uint8_t {
        HAND,
        FOREARM,
        UPPER_ARM,
        SHOULDER,
        CHEST,
        BELLY,
        THIGH,
        CALF,
        FOOT,
        NECK,
        HEAD,
        COUNT,
    };

    /// How the veins of the forearm meet in the crook of the arm.
    enum class Elbow : std::uint8_t {
        /// One vein crosses it, as the letter N has it.
        CROSSED,
        /// The middle one forks to both sides, as an M has it.
        FORKED,
        /// None crosses it.
        PARALLEL,
    };

    struct Vein {
        Part m_part = Part::HAND;
        std::uint8_t m_side = 0;
        bool m_isBranch = false;
        /// The drawing that alone has it, counted from 1, or 0 where both do.
        std::uint8_t m_onlyIn = 0;
        float m_width = 0.0f;
        float m_hides = 0.0f;
    };

    /// Reads `veins.mdca`. Returns `nullptr`, after logging the reason, when it does not hold what it should.
    [[nodiscard]] static std::unique_ptr<VeinNetwork> create(const ArrayFile& file);

    /// The veins in the order of their numbers, from 1.
    [[nodiscard]] const std::vector<Vein>& veins() const noexcept;

    /// How the veins of the character `recipe` describes meet in the crook of the arm on `side`.
    [[nodiscard]] static Elbow elbowOf(const CharacterRecipe& recipe, std::size_t side);

    /// The veins of the character `recipe` describes.
    [[nodiscard]] VeinPaint of(const CharacterRecipe& recipe) const;

private:
    VeinNetwork() = default;

    std::vector<Vein> m_veins;
};

}  // namespace MakersDozen::Creator
