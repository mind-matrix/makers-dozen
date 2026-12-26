#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/FabricWeave.h"
#include "MakersDozen/Creator/GarmentWear.h"
#include "MakersDozen/Creator/SoftMotion.h"

namespace MakersDozen::Creator {

/// Where the garments that come with the creator are, and those of a game.
inline constexpr std::string_view GARMENT_DIRECTORY = "garments/";
inline constexpr std::string_view OWN_GARMENT_DIRECTORY = "clothes/";

/// The clothes that are painted after a design.
inline constexpr std::array DESIGNED_CLOTHES{ClothSlot::OUTER, ClothSlot::TOP, ClothSlot::BOTTOM};

/// One of the garments of a character. Its teeth count as one.
struct OutfitPiece {
    /// Which garment of `SoftMotion` it is: its `ClothSlot`, or `ClothSlot::COUNT` and up for the game's own.
    std::size_t m_place = 0;
    /// The names of its files without their endings.
    std::string m_files{};
    /// `m_layer` is 0 for the teeth.
    GarmentWear m_wear{};
    /// Whether it is painted after the recipe's design for its `ClothSlot`; otherwise it brings its own pictures.
    bool m_isDesigned = false;
    /// The cloth of a garment of the creator's that is not designed.
    FabricLook m_cloth{};
    /// What its colours are multiplied by, as 0xRRGGBB, encoded as sRGB.
    std::uint32_t m_tint = 0xFFFFFF;

    [[nodiscard]] bool is(ClothSlot slot) const noexcept;
    /// Whether a game brought it.
    [[nodiscard]] bool isOwn() const noexcept;
    /// The name it goes by: that of its files without their directory.
    [[nodiscard]] std::string_view name() const noexcept;
};

/// Tells how the garment with the files it is given is worn; `nullptr` when nothing is known about it yet.
using WearLookup = std::function<const GarmentWear*(const std::string&)>;

/// The files of the teeth without their endings.
[[nodiscard]] std::string teethFiles();

/// What `recipe` wears, from the skin outwards. The game's own garments are left out while `ownWear` does not know
/// them. They take the place of those of the creator's in the same layer that cover the same: the chest for tops and
/// outerwear, the hips for bottoms, the feet for shoes. Among garments of the same layer, later ones lie further out.
[[nodiscard]] std::vector<OutfitPiece> outfitOf(const CharacterRecipe& recipe, const WearLookup& ownWear);

/// Whether something in `outfit` covers the chest.
[[nodiscard]] bool coversChest(const std::vector<OutfitPiece>& outfit) noexcept;

/// How far `outfit` stands off the shoulders, in metres.
[[nodiscard]] float standsOffShoulders(const std::vector<OutfitPiece>& outfit) noexcept;

/// Whether clothes that lie over the piece `index` of `outfit` hold it together, as a jacket does a shirt.
[[nodiscard]] bool isHeldTogether(const std::vector<OutfitPiece>& outfit, std::size_t index) noexcept;

/// The design of `recipe` for `slot`. Precondition: `slot` is one of `DESIGNED_CLOTHES`.
[[nodiscard]] const GarmentDesign& designOf(ClothSlot slot, const CharacterRecipe& recipe) noexcept;

}  // namespace MakersDozen::Creator
