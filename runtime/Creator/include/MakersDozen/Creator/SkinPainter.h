#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "MakersDozen/Creator/CharacterRecipe.h"

namespace MakersDozen::Creator {

/// An image of 8 bit red, green, blue and alpha, first row first.
struct ColourImage {
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
    std::vector<std::uint8_t> m_texels{};
};

/// Decodes a JPEG or PNG file. Returns `std::nullopt`, after logging the reason, when it is neither.
[[nodiscard]] std::optional<ColourImage> decodeImage(std::span<const std::byte> file);

/// The mip levels below `image`, each half the size of the one before, down to one texel. Colours are averaged as
/// light when `encoded` says they are sRGB.
[[nodiscard]] std::vector<ColourImage> mipLevels(const ColourImage& image, bool encoded);

/// One skin image and its share of a character's skin.
struct SkinShare {
    std::string m_name{};
    float m_share = 0.0f;
};

/// The skin images `recipe`'s age, ancestry and gender mix, by name (such as `young_asian_female`), with their shares,
/// which sum to 1; the greatest first. Shares too small to see are left out.
[[nodiscard]] std::vector<SkinShare> skinShares(const CharacterRecipe& recipe);

/// A short hair drawn on the skin, too fine to be a strand: where it starts and its direction, in texture coordinates.
struct HairMark {
    Junk::Core::Vec2 m_root{};
    Junk::Core::Vec2 m_along{};
    float m_strength = 1.0f;
};

/// Mixes skin images into one. Keeps the decoded images it used last, because a slider that moves through ages or
/// ancestries mixes the same few again and again.
class SkinPainter final {
public:
    /// Keeps `file`, a JPEG or PNG image, as the skin `name`.
    void addSkin(const std::string& name, std::vector<std::byte> file);

    /// Whether every skin of `shares` was added.
    [[nodiscard]] bool has(std::span<const SkinShare> shares) const;

    /// The mix of `shares`. Skins are mixed as pigment is: by how much light each lets through. Returns
    /// `std::nullopt`, after logging the reason, when a skin was not added, cannot be read or differs in size.
    [[nodiscard]] std::optional<ColourImage> mix(std::span<const SkinShare> shares);

private:
    struct Decoded {
        ColourImage m_image{};
        std::uint64_t m_lastUse = 0;
    };

    [[nodiscard]] const ColourImage* decoded(const std::string& name);

    std::map<std::string, std::vector<std::byte>, std::less<>> m_files;
    std::map<std::string, Decoded, std::less<>> m_decoded;
    std::uint64_t m_use = 0;
};

/// Draws `marks` into `image`, darkening it towards the sRGB colour `red`, `green`, `blue` by `strength`.
void drawHairMarks(ColourImage& image, std::span<const HairMark> marks, std::array<std::uint8_t, 3> colour);

}  // namespace MakersDozen::Creator
