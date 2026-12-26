#include "MakersDozen/Creator/Outfit.h"

#include <algorithm>
#include <span>

namespace MakersDozen::Creator {

namespace {

/// How much further than usual the loosest garments stand off the shoulders, in metres.
constexpr float LOOSE_SHOULDERS = 0.012f;
/// How many triangles inwards from the hem of a top the skin and the cloth under it are still seen, and from the edges
/// of trousers and shoes.
constexpr std::uint8_t HEM_RINGS = 9;
constexpr std::uint8_t BARE_RINGS = 3;

/// A garment that comes with the creator.
struct ClothStyle {
    std::string_view m_name{};
    /// How far it stands off the shoulders, in metres.
    float m_onShoulders = 0.0f;
    /// Whether it is painted after a design; otherwise it has a picture and a cloth of its own.
    bool m_isDesigned = true;
    FabricLook m_cloth{};
};

constexpr std::array<ClothStyle, static_cast<std::size_t>(TopGarment::COUNT)> TOPS{{
    {},
    {.m_name = "tee", .m_onShoulders = 0.018f},
    {.m_name = "fitted_tee", .m_onShoulders = 0.010f},
    {.m_name = "crop_top", .m_onShoulders = 0.010f},
    {.m_name = "sleeveless_top", .m_onShoulders = 0.012f},
    {.m_name = "long_sleeved_tee", .m_onShoulders = 0.014f},
    {.m_name = "sweater", .m_onShoulders = 0.022f},
    {.m_name = "shirt", .m_onShoulders = 0.018f},
    {.m_name = "blouse", .m_onShoulders = 0.018f},
    {.m_name = "dress", .m_onShoulders = 0.010f},
}};

constexpr std::array<ClothStyle, static_cast<std::size_t>(Outerwear::COUNT)> OUTERWEAR{{
    {},
    {.m_name = "field_jacket", .m_onShoulders = 0.030f},
    {.m_name = "coat", .m_onShoulders = 0.030f},
    {.m_name = "suit_jacket", .m_onShoulders = 0.030f},
    {.m_name = "gilet", .m_onShoulders = 0.030f},
    {.m_name = "waistcoat", .m_onShoulders = 0.026f},
}};

constexpr std::array<ClothStyle, static_cast<std::size_t>(BottomGarment::COUNT)> BOTTOMS{{
    {.m_name = "jeans"},
    {.m_name = "slim_jeans"},
    {.m_name = "leggings"},
    {.m_name = "cycling_shorts"},
    {.m_name = "skirt"},
    {.m_name = "long_skirt"},
    {.m_name = "denim_shorts"},
    {.m_name = "sport_shorts"},
    {.m_name = "suit_trousers"},
}};

constexpr std::array<ClothStyle, static_cast<std::size_t>(Footwear::COUNT)> SHOES{{
    {},
    {.m_name = "leather_shoes",
     .m_isDesigned = false,
     .m_cloth = {.m_roughness = 0.42f, .m_fibres = 0.0f, .m_reflectance = 0.045f, .m_depth = 0.0f}},
    {.m_name = "trainers",
     .m_isDesigned = false,
     .m_cloth = {.m_roughness = 0.72f, .m_fibres = 0.04f, .m_depth = 0.0f}},
}};

/// Everyone has teeth. They are bound to the head as shoes are to the feet.
constexpr ClothStyle TEETH{
    .m_name = "teeth",
    .m_isDesigned = false,
    .m_cloth = {.m_roughness = 0.26f, .m_fibres = 0.0f, .m_reflectance = 0.045f, .m_depth = 0.0f}};

/// How the creator's garments of a `ClothSlot` are worn, and the part of the body that a game's own garment covers when
/// it takes their place.
struct SlotWear {
    ClothSlot m_slot = ClothSlot::OUTER;
    GarmentWear m_wear{};
    ClothLayer m_layer = ClothLayer::TOP;
    BodyPart m_mainPart = BodyPart::CHEST;
};

constexpr std::uint8_t layerOf(ClothLayer layer) {
    return static_cast<std::uint8_t>(layer);
}

constexpr std::array<SlotWear, 4> SLOT_WEARS{{
    {.m_slot = ClothSlot::SHOES,
     .m_wear =
         {.m_layer = layerOf(ClothLayer::SHOES),
          .m_parts = {BodyPart::FEET},
          .m_clearance = 0.0f,
          .m_openRings = BARE_RINGS},
     .m_layer = ClothLayer::SHOES,
     .m_mainPart = BodyPart::FEET},
    {.m_slot = ClothSlot::BOTTOM,
     .m_wear =
         {.m_layer = layerOf(ClothLayer::BOTTOM),
          .m_parts = {BodyPart::HIPS, BodyPart::THIGHS},
          .m_clearance = 0.0030f,
          .m_openRings = BARE_RINGS},
     .m_layer = ClothLayer::BOTTOM,
     .m_mainPart = BodyPart::HIPS},
    {.m_slot = ClothSlot::TOP,
     .m_wear =
         {.m_layer = layerOf(ClothLayer::TOP),
          .m_parts = {BodyPart::CHEST, BodyPart::WAIST},
          .m_clearance = 0.0042f,
          .m_openRings = HEM_RINGS},
     .m_layer = ClothLayer::TOP,
     .m_mainPart = BodyPart::CHEST},
    {.m_slot = ClothSlot::OUTER,
     .m_wear =
         {.m_layer = layerOf(ClothLayer::OUTER),
          .m_parts = {BodyPart::CHEST, BodyPart::WAIST},
          .m_clearance = 0.0050f,
          .m_openRings = HEM_RINGS},
     .m_layer = ClothLayer::OUTER,
     .m_mainPart = BodyPart::CHEST},
}};

const ClothStyle& styleOf(ClothSlot slot, const CharacterRecipe& recipe) {
    switch (slot) {
        case ClothSlot::OUTER:
            return OUTERWEAR[static_cast<std::size_t>(recipe.m_outer)];
        case ClothSlot::TOP:
            return TOPS[static_cast<std::size_t>(wornTop(recipe))];
        case ClothSlot::BOTTOM:
            return BOTTOMS[static_cast<std::size_t>(wornBottom(recipe))];
        case ClothSlot::SHOES:
            return SHOES[static_cast<std::size_t>(recipe.m_footwear)];
        case ClothSlot::TEETH:
        case ClothSlot::COUNT:
            break;
    }
    return TEETH;
}

std::string filesOf(const ClothStyle& style) {
    return std::string(GARMENT_DIRECTORY) + std::string(style.m_name);
}

OutfitPiece pieceOf(ClothSlot slot, const ClothStyle& style, const GarmentWear& wear) {
    return {
        .m_place = static_cast<std::size_t>(slot),
        .m_files = filesOf(style),
        .m_wear = wear,
        .m_isDesigned = style.m_isDesigned,
        .m_cloth = style.m_cloth};
}

/// Whether one of the game's `own` garments is worn in place of the creator's of `slot`.
bool isReplaced(const SlotWear& slot, std::span<const OutfitPiece> own, const CharacterRecipe& recipe) {
    const bool isMissing = slot.m_slot == ClothSlot::TOP && recipe.m_top == TopGarment::NONE;
    return std::ranges::any_of(own, [&](const OutfitPiece& piece) {
        return piece.m_wear.m_parts.has(slot.m_mainPart) && (isMissing || piece.m_wear.isIn(slot.m_layer));
    });
}

}  // namespace

bool OutfitPiece::is(ClothSlot slot) const noexcept {
    return m_place == static_cast<std::size_t>(slot);
}

bool OutfitPiece::isOwn() const noexcept {
    return m_place >= static_cast<std::size_t>(ClothSlot::COUNT);
}

std::string_view OutfitPiece::name() const noexcept {
    const std::string_view files = m_files;
    const std::size_t slash = files.rfind('/');
    return slash == std::string_view::npos ? files : files.substr(slash + 1);
}

std::string teethFiles() {
    return filesOf(TEETH);
}

std::vector<OutfitPiece> outfitOf(const CharacterRecipe& recipe, const WearLookup& ownWear) {
    std::vector<OutfitPiece> own;
    for (std::size_t index = 0; index < recipe.m_garments.size(); ++index) {
        const OwnGarment& garment = recipe.m_garments[index];
        const std::string files = std::string(OWN_GARMENT_DIRECTORY) + garment.m_name;
        const GarmentWear* const wear = garment.m_name.empty() ? nullptr : ownWear(files);
        if (wear != nullptr) {
            own.push_back(
                {.m_place = static_cast<std::size_t>(ClothSlot::COUNT) + index,
                 .m_files = files,
                 .m_wear = *wear,
                 .m_tint = garment.m_tint});
        }
    }
    std::vector<OutfitPiece> outfit{pieceOf(ClothSlot::TEETH, TEETH, {.m_layer = 0})};
    for (const SlotWear& slot : SLOT_WEARS) {
        const ClothStyle& style = styleOf(slot.m_slot, recipe);
        if (style.m_name.empty() || isReplaced(slot, own, recipe)) {
            continue;
        }
        OutfitPiece& piece = outfit.emplace_back(pieceOf(slot.m_slot, style, slot.m_wear));
        if (style.m_onShoulders > 0.0f) {
            piece.m_wear.m_onShoulders =
                style.m_onShoulders + std::max(designOf(slot.m_slot, recipe).m_looseness, 0.0f) * LOOSE_SHOULDERS;
        }
    }
    outfit.insert(outfit.end(), own.begin(), own.end());
    std::ranges::stable_sort(outfit, {}, [](const OutfitPiece& piece) { return piece.m_wear.m_layer; });
    return outfit;
}

bool coversChest(const std::vector<OutfitPiece>& outfit) noexcept {
    return std::ranges::any_of(
        outfit, [](const OutfitPiece& piece) { return piece.m_wear.m_parts.has(BodyPart::CHEST); });
}

float standsOffShoulders(const std::vector<OutfitPiece>& outfit) noexcept {
    float furthest = 0.0f;
    for (const OutfitPiece& piece : outfit) {
        furthest = std::max(furthest, piece.m_wear.m_onShoulders);
    }
    return furthest;
}

bool isHeldTogether(const std::vector<OutfitPiece>& outfit, std::size_t index) noexcept {
    const GarmentWear& inner = outfit[index].m_wear;
    if (!inner.isFrom(ClothLayer::TOP) || !inner.m_parts.has(BodyPart::CHEST)) {
        return false;
    }
    return std::ranges::any_of(std::span(outfit).subspan(index + 1), [&](const OutfitPiece& piece) {
        return piece.m_wear.isFrom(ClothLayer::OUTER) && piece.m_wear.m_parts.has(BodyPart::CHEST);
    });
}

const GarmentDesign& designOf(ClothSlot slot, const CharacterRecipe& recipe) noexcept {
    return slot == ClothSlot::OUTER ? recipe.m_outerDesign
           : slot == ClothSlot::TOP ? recipe.m_topDesign
                                    : recipe.m_bottomDesign;
}

}  // namespace MakersDozen::Creator
