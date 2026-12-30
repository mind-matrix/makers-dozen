#pragma once

#include <cstdint>

#include "Junk/Core/Vec3.h"
#include "Junk/Core/Vec4.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/FabricWeave.h"

namespace MakersDozen::Creator {

/// The numbers that skin is drawn with, as `SkinMaterial` in `SkinSurface.slang` has them.
struct SkinLook {
    Junk::Core::Vec4 m_pigment{};
    Junk::Core::Vec4 m_relief{};
    Junk::Core::Vec4 m_surface{};
    Junk::Core::Vec4 m_veins{};
};

/// The numbers that eyes are drawn with, as `EyeMaterial` in `EyeSurface.slang` has them.
struct EyeLook {
    Junk::Core::Vec4 m_iris{};
    Junk::Core::Vec4 m_lids{};
};

/// The numbers that clothes are drawn with, as `ClothMaterial` in `ClothSurface.slang` has them.
struct ClothLook {
    Junk::Core::Vec4 m_weave{};
    Junk::Core::Vec4 m_finish{};
    Junk::Core::Vec4 m_tint{1.0f, 1.0f, 1.0f, 0.0f};
};

/// The colours of someone's hair, in linear light.
struct HairInks {
    /// The hair of the head where it leaves the skin, and at its tips.
    Junk::Core::Vec3 m_root{};
    Junk::Core::Vec3 m_tip{};
    Junk::Core::Vec3 m_brow{};
    Junk::Core::Vec3 m_lash{};
    Junk::Core::Vec3 m_beard{};
    Junk::Core::Vec3 m_body{};
    Junk::Core::Vec3 m_grey{};
    /// The share of hairs that are grey.
    float m_greying = 0.0f;
};

/// What the painted skin is multiplied by for a skin tone from -1, fairer, to 1, darker.
[[nodiscard]] Junk::Core::Vec3 skinPigment(float tone) noexcept;

/// The skin of `recipe` while its body rests and its heart is on the ground.
[[nodiscard]] SkinLook skinLook(const CharacterRecipe& recipe, bool isHead);

/// The eyes of `recipe`, without lids.
[[nodiscard]] EyeLook eyeLook(const CharacterRecipe& recipe);

/// `cloth` on a garment whose texture is `side` metres wide, which `darkness` of all light does not reach.
[[nodiscard]] ClothLook clothLook(const FabricLook& cloth, float side, float darkness);

/// Cloth whose pictures tell how rough it is and what of it is metal, its colours multiplied by `tint`, 0xRRGGBB
/// encoded as sRGB.
[[nodiscard]] ClothLook picturedLook(std::uint32_t tint);

[[nodiscard]] HairInks hairInks(const CharacterRecipe& recipe);

}  // namespace MakersDozen::Creator
