#include "MakersDozen/Character/ShapeComponents.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace MakersDozen::Character {

namespace {

using Junk::Components::property;
using Junk::Components::PropertyBinding;

}  // namespace

bool registerShapeComponents(Junk::Components::ComponentRegistry& registry) {
    std::vector<PropertyBinding<CharacterShapeComponent>> shape{
        property("parameters", &CharacterShapeComponent::m_parameters),
        property("values", &CharacterShapeComponent::m_values),
        property("raiseTargets", &CharacterShapeComponent::m_raiseTargets),
        property("lowerTargets", &CharacterShapeComponent::m_lowerTargets)};
    std::vector<PropertyBinding<BoneShapeComponent>> bone{
        property("targets", &BoneShapeComponent::m_targets), property("offsets", &BoneShapeComponent::m_offsets)};
    std::vector<PropertyBinding<CreatorKitComponent>> kit{
        property("character", &CreatorKitComponent::m_character),
        property("skinTints", &CreatorKitComponent::m_skinTints),
        property("skinTintLabels", &CreatorKitComponent::m_skinTintLabels),
        property("outfits", &CreatorKitComponent::m_outfits),
        property("outfitLabels", &CreatorKitComponent::m_outfitLabels),
        property("hairStyles", &CreatorKitComponent::m_hairStyles),
        property("hairStyleLabels", &CreatorKitComponent::m_hairStyleLabels),
        property("variants", &CreatorKitComponent::m_variants),
        property("hairStyleParts", &CreatorKitComponent::m_hairStyleParts),
        property("skinTint", &CreatorKitComponent::m_skinTint),
        property("outfit", &CreatorKitComponent::m_outfit),
        property("hairStyle", &CreatorKitComponent::m_hairStyle)};
    if (!registry.registerComponent<CharacterShapeComponent>(std::string(CHARACTER_SHAPE_TYPE), std::move(shape))) {
        return false;
    }
    if (!registry.registerComponent<BoneShapeComponent>(std::string(BONE_SHAPE_TYPE), std::move(bone))) {
        return false;
    }
    return registry.registerComponent<CreatorKitComponent>(std::string(CREATOR_KIT_TYPE), std::move(kit));
}

std::optional<std::size_t> creatorVariant(const CreatorKitComponent& kit, const CreatorPick& pick) {
    const std::size_t skinTints = std::max<std::size_t>(kit.m_skinTints.size(), 1);
    const std::size_t outfits = std::max<std::size_t>(kit.m_outfits.size(), 1);
    const std::size_t hairStyles = std::max<std::size_t>(kit.m_hairStyles.size(), 1);
    if (pick.m_skinTint >= skinTints || pick.m_outfit >= outfits || pick.m_hairStyle >= hairStyles) {
        return std::nullopt;
    }
    if (pick.m_outfit >= kit.m_variants.size()) {
        return std::nullopt;
    }
    return pick.m_outfit;
}

std::uint64_t creatorHiddenParts(const CreatorKitComponent& kit, std::size_t hairStyle) {
    if (hairStyle >= kit.m_hairStyleParts.size()) {
        return 0;
    }
    std::uint64_t others = 0;
    for (const std::int64_t parts : kit.m_hairStyleParts) {
        others |= static_cast<std::uint64_t>(parts);
    }
    return others & ~static_cast<std::uint64_t>(kit.m_hairStyleParts[hairStyle]);
}

CreatorPick creatorPickOf(const CreatorKitComponent& kit) {
    const auto index = [](std::int64_t value) { return static_cast<std::size_t>(std::max<std::int64_t>(value, 0)); };
    return CreatorPick{
        .m_skinTint = index(kit.m_skinTint), .m_outfit = index(kit.m_outfit), .m_hairStyle = index(kit.m_hairStyle)};
}

const CreatorKitComponent* findCreatorKit(
    Junk::Components::ComponentRegistry& registry,
    std::span<const Junk::Render::Entity> nodeEntities) {
    for (const Junk::Render::Entity entity : nodeEntities) {
        if (const CreatorKitComponent* kit = registry.get<CreatorKitComponent>(entity); kit != nullptr) {
            return kit;
        }
    }
    return nullptr;
}

}  // namespace MakersDozen::Character
