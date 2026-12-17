#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/Entity.h"

namespace MakersDozen::Character {

/// The component type name of `CharacterShapeComponent`, as md writes it on a character's root node.
inline constexpr std::string_view CHARACTER_SHAPE_TYPE = "md.CharacterShape";

/// The component type name of `BoneShapeComponent`, as md writes it on the bone nodes a body shape moves.
inline constexpr std::string_view BONE_SHAPE_TYPE = "md.BoneShape";

/// The component type name of `CreatorKitComponent`, as md writes it on the root node of each character a creator
/// offers.
inline constexpr std::string_view CREATOR_KIT_TYPE = "md.CreatorKit";

/// The body shape parameters a character can change at run time, one entry per parameter in each list. A parameter
/// reshapes the body towards its raise target as it goes above its base value and towards its lower target as it goes
/// below; an empty target name means the body cannot move that way.
struct CharacterShapeComponent {
    /// The parameters' names, such as `height`.
    std::vector<std::string> m_parameters{};
    /// The value, within [0, 1], the character was built at.
    std::vector<float> m_values{};
    /// The morph target the body reaches at value 1.
    std::vector<std::string> m_raiseTargets{};
    /// The morph target the body reaches at value 0.
    std::vector<std::string> m_lowerTargets{};
};

/// How far a bone's rest position moves when the body reaches each morph target that moves it: one offset per target,
/// in the parent bone's rest frame (the root bone's own), in metres.
struct BoneShapeComponent {
    std::vector<std::string> m_targets{};
    std::vector<Junk::Core::Vec3> m_offsets{};
};

/// The choices a character creator offers, on each character it built: every skin tint crossed with every outfit and
/// every hair style is a character of its own, named in `m_variants`, skin tint after skin tint, for each outfit after
/// outfit and for each hair style after hair style. A creator without skin tints, outfits or hair styles counts as
/// offering one of each.
struct CreatorKitComponent {
    /// The name of the spec the characters were built from.
    std::string m_character{};
    /// The skin tints' names and the labels to show for them.
    std::vector<std::string> m_skinTints{};
    std::vector<std::string> m_skinTintLabels{};
    /// The outfits' names and the labels to show for them.
    std::vector<std::string> m_outfits{};
    std::vector<std::string> m_outfitLabels{};
    /// The hair styles' names and the labels to show for them.
    std::vector<std::string> m_hairStyles{};
    std::vector<std::string> m_hairStyleLabels{};
    /// The name of every character the creator built, one per outfit; each shows every skin tint and hair style.
    std::vector<std::string> m_variants{};
    /// For each hair style, the parts of the character's mesh that only it draws: bit `i` for part `i`, as
    /// `Junk::Render::MeshRenderer::hiddenParts` counts them.
    std::vector<std::int64_t> m_hairStyleParts{};
    /// The skin tint, the outfit and the hair style this character wears, as indices into their lists.
    std::int64_t m_skinTint = 0;
    std::int64_t m_outfit = 0;
    std::int64_t m_hairStyle = 0;
};

/// One choice from each of a creator's lists, as indices into them.
struct CreatorPick {
    std::size_t m_skinTint = 0;
    std::size_t m_outfit = 0;
    std::size_t m_hairStyle = 0;

    bool operator==(const CreatorPick&) const = default;
};

/// Registers `CharacterShapeComponent`, `BoneShapeComponent` and `CreatorKitComponent` with `registry` under their
/// type names, every field a property named as md writes it (`parameters`, `values`, `raiseTargets`, `lowerTargets`;
/// `targets`, `offsets`; `character`, `skinTints`, `skinTintLabels`, `outfits`, `outfitLabels`, `hairStyles`,
/// `hairStyleLabels`, `variants`, `hairStyleParts`, `skinTint`, `outfit`, `hairStyle`). Returns `false` when a type
/// cannot be registered, such as when one already is.
bool registerShapeComponents(Junk::Components::ComponentRegistry& registry);

/// The index into `kit.m_variants` of the character wearing `pick`: the one wearing its outfit, as each character shows
/// every skin tint and hair style. `std::nullopt` when a choice is not one of the kit's or the kit names fewer
/// characters than it has outfits.
[[nodiscard]] std::optional<std::size_t> creatorVariant(const CreatorKitComponent& kit, const CreatorPick& pick);

/// The parts of the character's mesh to hide so that it shows hair style `hairStyle` alone: those the other hair
/// styles draw, less those `hairStyle` draws too. 0 when the kit has no such hair style.
[[nodiscard]] std::uint64_t creatorHiddenParts(const CreatorKitComponent& kit, std::size_t hairStyle);

/// The choices of the character the kit sits on, each index below zero read as zero.
[[nodiscard]] CreatorPick creatorPickOf(const CreatorKitComponent& kit);

/// The first of `nodeEntities` carrying a `CreatorKitComponent`, or null when none does.
[[nodiscard]] const CreatorKitComponent* findCreatorKit(
    Junk::Components::ComponentRegistry& registry,
    std::span<const Junk::Render::Entity> nodeEntities);

}  // namespace MakersDozen::Character
