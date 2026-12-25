#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "Junk/Core/Vec4.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/Print.h"
#include "MakersDozen/Creator/SkinCharts.h"
#include "MakersDozen/Creator/SkinMark.h"

namespace MakersDozen::Creator {

/// How many skins there are: three ages of three ancestries of two sexes.
inline constexpr std::uint32_t SKIN_COUNT = 18;

/// The most skins that are blended: those of two ages.
inline constexpr std::uint32_t MOST_BLENDED = 12;

/// One skin and its share of a character's skin. Skins are numbered by age (young, middle, old), then ancestry
/// (African, Asian, Caucasian), then sex (male, female).
struct SkinShare {
    std::uint32_t m_skin = 0;
    float m_share = 0.0f;
};

/// The skins `recipe`'s age, ancestry and gender blend, with their shares, which sum to 1; the greatest first. Shares
/// too small to see are left out.
[[nodiscard]] std::vector<SkinShare> skinShares(const CharacterRecipe& recipe);

/// How long hair with the follicle threshold `threshold` is kept, as `skins/regions.png` holds it: 0 is where no hair
/// grows.
[[nodiscard]] float keptRegion(float threshold) noexcept;

/// How much of the details all skins share each skin takes, as `training/creator_export/export_skins.py` takes them
/// apart. Immutable.
class SkinDetails final {
public:
    /// Reads `skins.mdca`. Returns `nullptr`, after logging the reason, when it is incomplete.
    [[nodiscard]] static std::unique_ptr<SkinDetails> create(const ArrayFile& file);

    /// How much of each detail the blend `shares` takes.
    [[nodiscard]] Junk::Core::Vec3 of(const std::vector<SkinShare>& shares) const;

    /// How strongly the details show in red, green and blue.
    [[nodiscard]] const Junk::Core::Vec3& colour() const noexcept;

private:
    SkinDetails() = default;

    std::array<Junk::Core::Vec3, SKIN_COUNT> m_shares{};
    Junk::Core::Vec3 m_colour{};
};

/// What a character's skin is painted from, laid out as the uniforms of `SkinCanvas.slang`.
struct SkinPaint {
    /// xy: the corner of a skin's tile in `skins/tones.png`, as a share of the image. z: the skin's share.
    std::array<Junk::Core::Vec4, MOST_BLENDED> m_tones{};
    /// xyz: how much of each detail. w: how many tones are blended.
    Junk::Core::Vec4 m_details{};
    /// xyz: how strongly the details show in red, green and blue.
    Junk::Core::Vec4 m_detailColour{};
    /// rgb: the colour hair gives the skin it grows from.
    Junk::Core::Vec4 m_hair{};
    /// x: how much the scalp takes of it everywhere. y: where a hair leaves it. z: the region it is kept from. w: how
    /// much the hair above shades it.
    Junk::Core::Vec4 m_scalp{};
    /// x: how much the skin under a beard takes of it everywhere. y: where a hair leaves it. z: the region the beard is
    /// grown from. w: how much shaved skin takes of it, as a share of the grown.
    Junk::Core::Vec4 m_beard{};
    /// x: how much the brows' skin takes of it. y: the share of spots that show on any skin. z: on skin that freckles.
    Junk::Core::Vec4 m_marks{};
};

/// What a mark is painted into the skin from, laid out as the uniforms of `SkinTattoo.slang` and `SkinScar.slang`.
struct MarkPaint {
    SkinPaint m_skin{};
    PrintPaint m_print{};
    /// xy: its middle on its chart, in metres.
    Junk::Core::Vec4 m_middle{};
    /// xyz: how the chart is stretched there, as `LaidMark::m_stretch`.
    Junk::Core::Vec4 m_stretch{};
    /// x: the mark's age. y: its width. z: its number. w: its pattern.
    Junk::Core::Vec4 m_look{};
};

/// The paint for `mark`, which lies on its chart as `laid`, on skin painted with `skin`. `shape` is the width of its
/// picture over the height.
[[nodiscard]] MarkPaint
paintFor(const SkinMark& mark, const SkinPaint& skin, const LaidMark& laid, float shape) noexcept;

/// The paint for the skin of `recipe`, whose hair has the colour `hair`.
[[nodiscard]] SkinPaint
paintFor(const CharacterRecipe& recipe, const SkinDetails& details, const Junk::Core::Vec3& hair);

}  // namespace MakersDozen::Creator
