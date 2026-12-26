#include "MakersDozen/Creator/WornAccessory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>

#include "Choices.h"

namespace MakersDozen::Creator {

namespace {

constexpr float MOST_TURN = 180.0f;

/// Where on the body something is worn.
enum class Spot : std::uint8_t {
    NOWHERE,
    EYES,
    HEAD,
    HAIR,
    EARLOBE,
    HELIX,
    NOSTRIL,
    SEPTUM,
    BROW,
    LIP,
    CHIN,
    /// Of what lies here, at the wrist and in the hair, several different things go together.
    CHEST,
    COLLAR,
    FINGER,
    WRIST,
    BACK,
};

struct Traits {
    std::string_view m_file{};
    Spot m_spot = Spot::NOWHERE;
    bool m_hasSides = false;
    /// Whether nothing can be worn in the hair under it.
    bool m_coversHair = false;
};

constexpr std::array<Traits, static_cast<std::size_t>(AccessoryKind::COUNT)> TRAITS{{
    {},
    {.m_file = "round_glasses", .m_spot = Spot::EYES},
    {.m_file = "square_glasses", .m_spot = Spot::EYES},
    {.m_file = "cat_eye_glasses", .m_spot = Spot::EYES},
    {.m_file = "aviator_glasses", .m_spot = Spot::EYES},
    {.m_file = "half_rim_glasses", .m_spot = Spot::EYES},
    {.m_file = "sports_glasses", .m_spot = Spot::EYES},
    {.m_file = "eye_patch", .m_spot = Spot::EYES, .m_hasSides = true},
    {.m_file = "beanie", .m_spot = Spot::HEAD, .m_coversHair = true},
    {.m_file = "baseball_cap", .m_spot = Spot::HEAD, .m_coversHair = true},
    {.m_file = "cap_backwards", .m_spot = Spot::HEAD, .m_coversHair = true},
    {.m_file = "bucket_hat", .m_spot = Spot::HEAD, .m_coversHair = true},
    {.m_file = "fedora", .m_spot = Spot::HEAD, .m_coversHair = true},
    {.m_file = "sun_hat", .m_spot = Spot::HEAD, .m_coversHair = true},
    {.m_file = "hard_hat", .m_spot = Spot::HEAD, .m_coversHair = true},
    {.m_file = "motorcycle_helmet", .m_spot = Spot::HEAD, .m_coversHair = true},
    {.m_file = "bicycle_helmet", .m_spot = Spot::HEAD, .m_coversHair = true},
    {.m_file = "hair_band", .m_spot = Spot::HEAD},
    {.m_file = "sweat_band", .m_spot = Spot::HEAD},
    {.m_file = "crown", .m_spot = Spot::HEAD},
    {.m_file = "tiara", .m_spot = Spot::HEAD},
    {.m_file = "headphones", .m_spot = Spot::HEAD},
    {.m_file = "stud_earring", .m_spot = Spot::EARLOBE, .m_hasSides = true},
    {.m_file = "gem_earring", .m_spot = Spot::EARLOBE, .m_hasSides = true},
    {.m_file = "hoop_earring", .m_spot = Spot::EARLOBE, .m_hasSides = true},
    {.m_file = "drop_earring", .m_spot = Spot::EARLOBE, .m_hasSides = true},
    {.m_file = "helix_ring", .m_spot = Spot::HELIX, .m_hasSides = true},
    {.m_file = "nose_stud", .m_spot = Spot::NOSTRIL, .m_hasSides = true},
    {.m_file = "nose_ring", .m_spot = Spot::NOSTRIL, .m_hasSides = true},
    {.m_file = "septum_ring", .m_spot = Spot::SEPTUM},
    {.m_file = "brow_barbell", .m_spot = Spot::BROW, .m_hasSides = true},
    {.m_file = "lip_ring", .m_spot = Spot::LIP, .m_hasSides = true},
    {.m_file = "labret_stud", .m_spot = Spot::CHIN},
    {.m_file = "chain_necklace", .m_spot = Spot::CHEST},
    {.m_file = "pendant_necklace", .m_spot = Spot::CHEST},
    {.m_file = "dog_tags", .m_spot = Spot::CHEST},
    {.m_file = "pearl_necklace", .m_spot = Spot::CHEST},
    {.m_file = "choker", .m_spot = Spot::COLLAR},
    {.m_file = "necktie", .m_spot = Spot::COLLAR},
    {.m_file = "bow_tie", .m_spot = Spot::COLLAR},
    {.m_file = "band_ring", .m_spot = Spot::FINGER, .m_hasSides = true},
    {.m_file = "gem_ring", .m_spot = Spot::FINGER, .m_hasSides = true},
    {.m_file = "signet_ring", .m_spot = Spot::FINGER, .m_hasSides = true},
    {.m_file = "round_watch", .m_spot = Spot::WRIST, .m_hasSides = true},
    {.m_file = "diver_watch", .m_spot = Spot::WRIST, .m_hasSides = true},
    {.m_file = "square_watch", .m_spot = Spot::WRIST, .m_hasSides = true},
    {.m_file = "smart_watch", .m_spot = Spot::WRIST, .m_hasSides = true},
    {.m_file = "bangle", .m_spot = Spot::WRIST, .m_hasSides = true},
    {.m_file = "chain_bracelet", .m_spot = Spot::WRIST, .m_hasSides = true},
    {.m_file = "bead_bracelet", .m_spot = Spot::WRIST, .m_hasSides = true},
    {.m_file = "leather_cuff", .m_spot = Spot::WRIST, .m_hasSides = true},
    {.m_file = "barrette", .m_spot = Spot::HAIR, .m_hasSides = true},
    {.m_file = "bobby_pins", .m_spot = Spot::HAIR, .m_hasSides = true},
    {.m_file = "snap_clip", .m_spot = Spot::HAIR, .m_hasSides = true},
    {.m_file = "hair_bow", .m_spot = Spot::HAIR, .m_hasSides = true},
    {.m_file = "flower_clip", .m_spot = Spot::HAIR, .m_hasSides = true},
    {.m_file = "backpack", .m_spot = Spot::BACK},
}};

constexpr std::array<FinishLook, static_cast<std::size_t>(Finish::COUNT)> LOOKS{{
    {.m_metalness = 1.0f, .m_roughness = 0.16f},
    {.m_metalness = 1.0f, .m_roughness = 0.36f},
    {.m_roughness = 0.16f},
    {.m_roughness = 0.62f},
    {.m_roughness = 0.50f},
    {.m_roughness = 0.92f},
    {.m_roughness = 0.84f},
    {.m_roughness = 0.70f},
    {.m_roughness = 0.42f},
    {.m_roughness = 0.05f},
    {.m_roughness = 0.20f},
    {.m_roughness = 0.05f},
}};

const Traits& traitsOf(AccessoryKind kind) noexcept {
    return TRAITS[static_cast<std::size_t>(kind)];
}

bool sharesSide(const WornAccessory& a, const WornAccessory& b) {
    const bool isAnywhere = !hasSides(a.m_kind) || !hasSides(b.m_kind);
    return isAnywhere || a.m_side == b.m_side || a.m_side == WornSide::BOTH || b.m_side == WornSide::BOTH;
}

/// Whether `later` takes the place of `earlier`.
bool replaces(const WornAccessory& later, const WornAccessory& earlier) {
    const Spot spot = traitsOf(later.m_kind).m_spot;
    if (traitsOf(earlier.m_kind).m_spot != spot || !sharesSide(later, earlier)) {
        return false;
    }
    switch (spot) {
        case Spot::CHEST:
        case Spot::WRIST:
        case Spot::HAIR:
            return later.m_kind == earlier.m_kind;
        case Spot::FINGER:
            return later.m_finger == earlier.m_finger;
        default:
            return true;
    }
}

}  // namespace

bool setAccessoryValue(WornAccessory& accessory, std::string_view name, double value) noexcept {
    const auto shifted = [&](float& shift) {
        shift = std::clamp(static_cast<float>(value), -1.0f, 1.0f);
        return true;
    };
    if (name.empty()) {
        accessory.m_kind = choiceOf<AccessoryKind>(value);
        return true;
    }
    if (name == "Side") {
        accessory.m_side = choiceOf<WornSide>(value);
        return true;
    }
    if (name == "Finger") {
        accessory.m_finger =
            static_cast<std::uint32_t>(std::clamp(std::round(value), 1.0, static_cast<double>(FINGERS)));
        return true;
    }
    if (name == "Up") {
        return shifted(accessory.m_up);
    }
    if (name == "Along") {
        return shifted(accessory.m_along);
    }
    if (name == "Size") {
        return shifted(accessory.m_size);
    }
    if (name == "Turn") {
        accessory.m_turn = std::clamp(static_cast<float>(value), -MOST_TURN, MOST_TURN);
        return true;
    }
    if (name == "Opacity") {
        accessory.m_opacity = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
        return true;
    }
    for (std::size_t zone = 0; zone < WornAccessory::ZONES; ++zone) {
        const char number = static_cast<char>('1' + zone);
        if (name.size() == 7 && name.starts_with("Finish") && name.back() == number) {
            accessory.m_zones[zone].m_finish = choiceOf<Finish>(value);
            return true;
        }
        if (name.size() == 7 && name.starts_with("Colour") && name.back() == number) {
            accessory.m_zones[zone].m_colour = colourOf(value);
            return true;
        }
    }
    return false;
}

std::string_view accessoryFile(AccessoryKind kind) noexcept {
    return traitsOf(kind).m_file;
}

bool hasSides(AccessoryKind kind) noexcept {
    return traitsOf(kind).m_hasSides;
}

bool isRing(AccessoryKind kind) noexcept {
    return traitsOf(kind).m_spot == Spot::FINGER;
}

bool isOnWrist(AccessoryKind kind) noexcept {
    return traitsOf(kind).m_spot == Spot::WRIST;
}

bool isOverOuterwear(AccessoryKind kind) noexcept {
    return traitsOf(kind).m_spot == Spot::BACK;
}

std::vector<WornAccessory> wornTogether(std::span<const WornAccessory> accessories) {
    std::vector<WornAccessory> worn;
    for (auto accessory = accessories.begin(); accessory != accessories.end(); ++accessory) {
        const bool isReplaced = std::any_of(
            accessory + 1, accessories.end(), [&](const WornAccessory& later) { return replaces(later, *accessory); });
        if (accessory->m_kind != AccessoryKind::NONE && !isReplaced) {
            worn.push_back(*accessory);
        }
    }
    if (std::ranges::any_of(worn, [](const WornAccessory& one) { return traitsOf(one.m_kind).m_coversHair; })) {
        std::erase_if(worn, [](const WornAccessory& one) { return traitsOf(one.m_kind).m_spot == Spot::HAIR; });
    }
    return worn;
}

FinishLook finishLook(Finish finish) noexcept {
    return LOOKS[static_cast<std::size_t>(finish)];
}

}  // namespace MakersDozen::Creator
