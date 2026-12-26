#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace MakersDozen::Creator {

/// What can be worn besides clothes. Each is modelled in a file of `data/creator/accessories`.
enum class AccessoryKind : std::uint32_t {
    NONE,
    ROUND_GLASSES,
    SQUARE_GLASSES,
    CAT_EYE_GLASSES,
    AVIATOR_GLASSES,
    HALF_RIM_GLASSES,
    SPORTS_GLASSES,
    EYE_PATCH,
    BEANIE,
    BASEBALL_CAP,
    CAP_BACKWARDS,
    BUCKET_HAT,
    FEDORA,
    SUN_HAT,
    HARD_HAT,
    MOTORCYCLE_HELMET,
    BICYCLE_HELMET,
    HAIR_BAND,
    SWEAT_BAND,
    CROWN,
    TIARA,
    HEADPHONES,
    STUD_EARRING,
    GEM_EARRING,
    HOOP_EARRING,
    DROP_EARRING,
    HELIX_RING,
    NOSE_STUD,
    NOSE_RING,
    SEPTUM_RING,
    BROW_BARBELL,
    LIP_RING,
    LABRET_STUD,
    CHAIN_NECKLACE,
    PENDANT_NECKLACE,
    DOG_TAGS,
    PEARL_NECKLACE,
    CHOKER,
    NECKTIE,
    BOW_TIE,
    BAND_RING,
    GEM_RING,
    SIGNET_RING,
    ROUND_WATCH,
    DIVER_WATCH,
    SQUARE_WATCH,
    SMART_WATCH,
    BANGLE,
    CHAIN_BRACELET,
    BEAD_BRACELET,
    LEATHER_CUFF,
    BARRETTE,
    BOBBY_PINS,
    SNAP_CLIP,
    HAIR_BOW,
    FLOWER_CLIP,
    BACKPACK,
    COUNT,
};

/// The side of the body something is worn on: the character's own left or right.
enum class WornSide : std::uint32_t {
    LEFT,
    RIGHT,
    BOTH,
    COUNT,
};

/// What a part of an accessory is made of.
enum class Finish : std::uint32_t {
    POLISHED_METAL,
    BRUSHED_METAL,
    /// Lacquer, enamel, acetate or hard plastic.
    GLOSSY,
    MATT,
    LEATHER,
    KNIT,
    WOVEN,
    RUBBER,
    WOOD,
    GEM,
    PEARL,
    /// Lets see what is behind it.
    GLASS,
    COUNT,
};

/// The most fingers a ring can be worn on per hand, the thumb being the first.
inline constexpr std::uint32_t FINGERS = 5;

/// An accessory as it is worn: what it is, where, and what its parts are made of.
struct WornAccessory {
    /// The parts of an accessory that are for the wearer to choose. An accessory with fewer takes no notice of the
    /// rest.
    static constexpr std::size_t ZONES = 3;

    struct Zone {
        Finish m_finish = Finish::POLISHED_METAL;
        /// As 0xRRGGBB, encoded as sRGB.
        std::uint32_t m_colour = 0xD8D8DC;

        friend bool operator==(const Zone&, const Zone&) = default;
    };

    AccessoryKind m_kind = AccessoryKind::NONE;
    /// For what can be worn on either side.
    WornSide m_side = WornSide::LEFT;
    /// For rings, from 1 on.
    std::uint32_t m_finger = 4;
    /// How far it is moved up and along the body, each from -1 to 1.
    float m_up = 0.0f;
    float m_along = 0.0f;
    /// From -1 to 1: how much smaller or larger it is than usual.
    float m_size = 0.0f;
    /// Counterclockwise as seen from outside, in degrees, for what is a single stiff piece.
    float m_turn = 0.0f;
    std::array<Zone, ZONES> m_zones{};
    /// How much of what is behind them its parts of glass hide.
    float m_opacity = 0.35f;

    friend bool operator==(const WornAccessory&, const WornAccessory&) = default;
};

/// Sets what `name` names in `accessory` to `value`, brought into its range: what it is, as the value of an
/// `AccessoryKind` (an empty name); its `Side`, as that of a `WornSide`; its `Finger`, `Up`, `Along`, `Size`, `Turn` or
/// `Opacity`; or, for the zones 1 to 3, a `Finish` as in `Finish1` or a colour as in `Colour1`. Returns `false`,
/// changing nothing, for another name. Precondition: `value` is finite.
[[nodiscard]] bool setAccessoryValue(WornAccessory& accessory, std::string_view name, double value) noexcept;

/// The name of the file `kind` is modelled in, without its folder and ending. Empty for none.
[[nodiscard]] std::string_view accessoryFile(AccessoryKind kind) noexcept;

/// Whether `kind` can be worn on either side of the body, and whether on each finger.
[[nodiscard]] bool hasSides(AccessoryKind kind) noexcept;
[[nodiscard]] bool isRing(AccessoryKind kind) noexcept;

/// Whether `kind` goes around the wrist, where sleeves make room for it.
[[nodiscard]] bool isOnWrist(AccessoryKind kind) noexcept;

/// Whether `kind` goes over all clothes, also over outerwear, under which other accessories are worn.
[[nodiscard]] bool isOverOuterwear(AccessoryKind kind) noexcept;

/// Those of `accessories` that are worn: of any that would be in the same place, such as two hats, the last one only,
/// and no hair clips under a hat that covers the hair.
[[nodiscard]] std::vector<WornAccessory> wornTogether(std::span<const WornAccessory> accessories);

/// How a finish looks to the shaders and in other programs.
struct FinishLook {
    /// Whether it mirrors light in its own colour, from 0 to 1.
    float m_metalness = 0.0f;
    /// Perceptual, from 0 to 1.
    float m_roughness = 0.5f;
};

[[nodiscard]] FinishLook finishLook(Finish finish) noexcept;

}  // namespace MakersDozen::Creator
