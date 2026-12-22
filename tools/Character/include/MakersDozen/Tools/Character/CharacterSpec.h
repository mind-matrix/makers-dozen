#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyEvaluator.h"
#include "MakersDozen/Tools/Character/RigReduction.h"
#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Character {

/// The `formatVersion` this build reads.
inline constexpr std::uint32_t CHARACTER_SPEC_FORMAT_VERSION = 1;

/// What a character is for, which sets its default budgets.
enum class CharacterRole : std::uint8_t {
    /// A main character: more triangles and a larger texture.
    HERO,
    /// A crowd character.
    NPC,
};

/// Which ragdoll a character gets.
enum class RagdollProfile : std::uint8_t {
    /// 16 bodies: pelvis, lower spine, chest, head, upper arms, forearms, hands, thighs, shins and feet.
    FULL,
    /// 12 bodies: the full profile without hands and feet.
    REDUCED,
};

/// How far the ragdoll's joints may bend.
enum class JointLimitStyle : std::uint8_t {
    /// Derived from the phenotype: elderly past age 0.8, default otherwise.
    AUTO,
    /// An adult's range of motion.
    DEFAULT,
    /// A narrower range of motion.
    ELDERLY,
};

/// An image laid over the skin.
struct DecalSpec {
    /// The image file, relative to the spec.
    std::string m_image;
    /// The decal's centre in the body's texture coordinates, each in [0, 1].
    std::array<double, 2> m_center{0.5, 0.5};
    /// The decal's width and height in texture coordinates, each in (0, 1].
    std::array<double, 2> m_size{0.1, 0.1};
    /// How strongly the image covers the skin, in [0, 1].
    double m_opacity = 1.0;
};

/// The skin's look.
struct SkinSpec {
    /// Eumelanin amount, in [0, 1]: 0 is the palest skin, 1 the darkest.
    double m_melanin = 0.35;
    /// Blood under the skin, in [0, 1]: redness and flush.
    double m_hemoglobin = 0.5;
    /// Base roughness of the skin's surface, in [0, 1].
    double m_roughness = 0.55;
    /// Strength of the pore detail, in [0, 1].
    double m_pores = 0.5;
    /// How uneven the skin's tone is, in [0, 1]: blotches of melanin and blood a few millimetres to centimetres across.
    double m_mottling = 0.5;
    /// Strength of the wrinkle detail, in [0, 1]; when absent, it follows age.
    std::optional<double> m_wrinkles;
    std::vector<DecalSpec> m_decals;
};

/// How the character's surfaces are shaded beyond glTF's metallic-roughness model. Each needs the matching JunkEngine
/// shader family or feature in the app that draws the character, so all are off unless asked for.
struct ShadingSpec {
    /// How much light scatters under the skin, in [0, 1]: above 0, skin is drawn with the engine's `Skin` family.
    double m_skinScattering = 0.0;
    /// Whether hair, brows and lashes get highlights that run along their strands (the engine's `Strand` family).
    bool m_hairStrands = false;
    /// Whether clothing gets a woven detail normal up close and a cloth sheen.
    bool m_clothWeave = false;
};

/// The character's level-of-detail budget.
struct LodSpec {
    /// Triangles of the most detailed mesh, body and clothing together.
    std::uint32_t m_lod0Triangles = 0;
    /// How many coarser levels the cook makes, 0 to 4.
    std::uint32_t m_levels = 2;
    /// The fraction of triangles each level keeps of the one before, in [0.05, 0.95].
    double m_ratio = 0.375;
};

/// The ragdoll the character gets.
struct RagdollSpec {
    RagdollProfile m_profile = RagdollProfile::FULL;
    JointLimitStyle m_limits = JointLimitStyle::AUTO;
};

/// A skin tone the in-game creator offers in place of the spec's own melanin and hemoglobin.
struct SkinTintSpec {
    /// The tint's name: letters, digits, `_` and `-`, which names its character variants.
    std::string m_name;
    /// What a player sees; the name when the spec gives none.
    std::string m_label;
    /// Eumelanin amount, in [0, 1].
    double m_melanin = 0.35;
    /// Blood under the skin, in [0, 1].
    double m_hemoglobin = 0.5;
};

/// An outfit the in-game creator offers in place of the spec's own clothing.
struct OutfitSpec {
    /// The outfit's name: letters, digits, `_` and `-`, which names its character variants.
    std::string m_name;
    /// What a player sees; the name when the spec gives none.
    std::string m_label;
    /// Wardrobe item ids, worn in order from the skin outward.
    std::vector<std::string> m_clothing;
    /// sRGB colours, each channel in [0, 1], that replace the flat colour of the untextured garments they name.
    std::map<std::string, std::array<double, 3>> m_colours;
};

/// A hair style the in-game creator offers, worn over whichever outfit a player picks.
struct HairStyleSpec {
    /// The style's name: letters, digits, `_` and `-`, which names its character variants.
    std::string m_name;
    /// What a player sees; the name when the spec gives none.
    std::string m_label;
    /// Wardrobe item ids worn after the outfit's clothing; empty for no hair.
    std::vector<std::string> m_clothing;
};

/// A phenotype parameter a player can slide: the slider's ends set it to `m_range[0]` and `m_range[1]`.
struct ShapeParameterSpec {
    /// One of `gender`, `age`, `muscle`, `weight`, `height`, `proportions`, `cupsize` and `firmness`.
    std::string m_name;
    /// The parameter's values at the slider's ends, in [0, 1] and increasing; the spec's own body lies within them.
    std::array<double, 2> m_range{0.0, 1.0};

    bool operator==(const ShapeParameterSpec&) const = default;
};

/// What an in-game creator lets a player change about the character.
struct CreatorSpec {
    /// The phenotype parameters a player can slide.
    std::vector<ShapeParameterSpec> m_shape;
    /// The skin tints a player picks from; empty to keep the spec's own skin.
    std::vector<SkinTintSpec> m_skinTints;
    /// The outfits a player picks from; empty to keep the spec's own clothing.
    std::vector<OutfitSpec> m_outfits;
    /// The hair styles a player picks from; empty to wear no more than the clothing.
    std::vector<HairStyleSpec> m_hairStyles;
};

/// A character's authored description, read from a `.character.json` file.
struct CharacterSpec {
    /// The character's name: letters, digits, `_` and `-`, which name its output files.
    std::string m_name;
    CharacterRole m_role = CharacterRole::NPC;
    Phenotype m_phenotype;
    RigProfile m_rig = RigProfile::STANDARD;
    SkinSpec m_skin;
    ShadingSpec m_shading;
    /// Wardrobe item ids, worn in order from the skin outward.
    std::vector<std::string> m_clothing;
    LodSpec m_lod;
    RagdollSpec m_ragdoll;
    /// Side length in texels of the character's square texture atlas.
    std::uint32_t m_textureSize = 0;
    /// Motion clip files, relative to the spec's directory: `.clip.json` files as `md motion prepare` writes them, or
    /// `.keys.json` files of hand-keyed poses; each becomes an animation fitted to the character.
    std::vector<std::string> m_clips;
    /// What an in-game creator may change; absent for a character that is built only as it is.
    std::optional<CreatorSpec> m_creator;
};

/// The phenotype parameters a creator may offer as sliders, in the order the spec documents them.
[[nodiscard]] std::span<const std::string_view> creatorShapeParameters() noexcept;

/// The value of the phenotype parameter `name` in `phenotype`; `name` must be one of `creatorShapeParameters()`.
[[nodiscard]] double phenotypeValue(const Phenotype& phenotype, std::string_view name) noexcept;

/// `phenotype` with the parameter `name`, one of `creatorShapeParameters()`, set to `value`.
[[nodiscard]] Phenotype withPhenotypeValue(Phenotype phenotype, std::string_view name, double value) noexcept;

/// The default triangle budget of the most detailed mesh for `role`.
[[nodiscard]] std::uint32_t defaultLod0Triangles(CharacterRole role) noexcept;

/// The default atlas size for `role`.
[[nodiscard]] std::uint32_t defaultTextureSize(CharacterRole role) noexcept;

/// The joint limits `spec` resolves to: `AUTO` becomes `ELDERLY` past age 0.8 and `DEFAULT` otherwise.
[[nodiscard]] JointLimitStyle resolvedJointLimits(const CharacterSpec& spec) noexcept;

/// The name of `role`, `profile` or `style`, as the spec writes it.
[[nodiscard]] std::string_view characterRoleName(CharacterRole role) noexcept;
[[nodiscard]] std::string_view ragdollProfileName(RagdollProfile profile) noexcept;
[[nodiscard]] std::string_view jointLimitStyleName(JointLimitStyle style) noexcept;

/// Parses the JSON text of a character spec. Every field but `formatVersion` and `name` is optional; unknown fields
/// are refused so that a misspelt one is not silently ignored. A `creator` with outfits refuses the spec's own
/// `clothing`, since the outfits replace it, holds at most 8 skin tints, 8 outfits and 8 hair styles, and refuses a
/// hair style that wears a garment the clothing or an outfit already wears. Fails with `INVALID_ARGUMENT` naming the
/// first field that is wrong.
[[nodiscard]] Common::ToolResult<CharacterSpec> parseCharacterSpec(std::string_view text);

}  // namespace MakersDozen::Tools::Character
