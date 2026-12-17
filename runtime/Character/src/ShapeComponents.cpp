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
        property("variants", &CreatorKitComponent::m_variants),
        property("skinTint", &CreatorKitComponent::m_skinTint),
        property("outfit", &CreatorKitComponent::m_outfit)};
    if (!registry.registerComponent<CharacterShapeComponent>(std::string(CHARACTER_SHAPE_TYPE), std::move(shape))) {
        return false;
    }
    if (!registry.registerComponent<BoneShapeComponent>(std::string(BONE_SHAPE_TYPE), std::move(bone))) {
        return false;
    }
    return registry.registerComponent<CreatorKitComponent>(std::string(CREATOR_KIT_TYPE), std::move(kit));
}

std::optional<std::size_t> creatorVariant(const CreatorKitComponent& kit, std::size_t skinTint, std::size_t outfit) {
    const std::size_t skinTints = std::max<std::size_t>(kit.m_skinTints.size(), 1);
    const std::size_t outfits = std::max<std::size_t>(kit.m_outfits.size(), 1);
    if (skinTint >= skinTints || outfit >= outfits) {
        return std::nullopt;
    }
    const std::size_t variant = skinTint * outfits + outfit;
    if (variant >= kit.m_variants.size()) {
        return std::nullopt;
    }
    return variant;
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
