#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "Junk/Core/Vec4.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/Creases.h"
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

/// How dark the skin of `recipe` is, from 0 to 1.
[[nodiscard]] float skinDarkness(const CharacterRecipe& recipe) noexcept;

/// What a character's skin is painted from, laid out as the uniforms of `SkinCanvas.slang` and `SkinRelief.slang`.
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
    /// x: how much the brows' skin takes of it. y: how dark the roots of the lashes are.
    Junk::Core::Vec4 m_marks{};
    /// x: 1 for the texture of the head, 0 for that of the body. y: the size of a texel as a share of the texture. z: a
    /// number from 0 to 1 that tells the person from others.
    Junk::Core::Vec4 m_canvas{};
    /// rgb: the colour the lips lean to, before the pigment of the skin. a: by how much.
    Junk::Core::Vec4 m_lips{};
    /// x: how much blood reddens where it does. y: how unevenly it lies. z: how much of the small vessels of the nose
    /// and the cheeks shows. w: how much rougher matt skin is.
    Junk::Core::Vec4 m_blood{};
    /// x: how much the sun has tanned what it reaches. y: how uneven the pigment is. z: the share of pale spots on the
    /// limbs. w: the share of bruises on the hands and forearms.
    Junk::Core::Vec4 m_pigment{};
    /// The shares of freckles on any skin (x) and where the sun reaches (y), of sun spots (z) and of cherry spots (w).
    Junk::Core::Vec4 m_spots{};
    /// x: how high the crinkles of old skin are, in metres. y: how strongly a scanned face shows. z: how steep the skin
    /// is where its colour changes. w: how clearly the muscles of the head show.
    Junk::Core::Vec4 m_folds{};
    /// How strongly pores (x) and furrows (y) show in the relief, and how dark they are (z, w).
    Junk::Core::Vec4 m_grain{};
    /// rgb: the light that aged skin still sends back. w: how rough oily skin is.
    Junk::Core::Vec4 m_finish{};
    /// x: how full the veins of the head are at rest.
    Junk::Core::Vec4 m_veins{};
    Creases::Looks m_creases{};

    friend bool operator==(const SkinPaint&, const SkinPaint&) = default;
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

/// The paint for the skin of `recipe`, whose hair has the colour `hair`, in the texture of the head when `isHead` says
/// so and in that of the body otherwise, with `texels` a side.
[[nodiscard]] SkinPaint paintFor(
    const CharacterRecipe& recipe,
    const SkinDetails& details,
    const Creases& creases,
    const Junk::Core::Vec3& hair,
    bool isHead,
    std::uint32_t texels);

/// Whether `a` and `b` give the same colours, though maybe another relief.
[[nodiscard]] bool sameColours(const SkinPaint& a, const SkinPaint& b) noexcept;

}  // namespace MakersDozen::Creator
