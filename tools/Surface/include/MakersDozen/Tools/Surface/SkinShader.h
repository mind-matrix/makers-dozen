#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Surface/Image.h"
#include "MakersDozen/Tools/Surface/SurfaceShader.h"

namespace MakersDozen::Tools::Surface {

/// The skin's layer strengths, each in [0, 1].
struct SkinLayers {
    /// Eumelanin: 0 is the palest skin, 1 the darkest.
    double m_melanin = 0.35;
    /// Blood under the skin: redness.
    double m_hemoglobin = 0.5;
    /// Pore detail in the normal map, or in the roughness where the texture is too coarse to draw pores.
    double m_pores = 0.5;
    /// Uneven tone: blotches of melanin and blood a few millimetres to centimetres across.
    double m_mottling = 0.5;
    /// Wrinkle detail in the normal map.
    double m_wrinkles = 0.0;
    /// Perceptual roughness of the skin's surface.
    double m_roughness = 0.55;
};

/// An image laid over the skin in the body's texture space.
struct SkinDecal {
    RgbaImage m_image;
    /// Centre and size in texture coordinates.
    std::array<double, 2> m_center{0.5, 0.5};
    std::array<double, 2> m_size{0.1, 0.1};
    double m_opacity = 1.0;
};

/// The skin's albedo in linear light for `melanin` and `hemoglobin`, each in [0, 1]: a pale base reflectance
/// attenuated by the two chromophores' absorption, Beer-Lambert style, so one control spans the range of skin tones.
[[nodiscard]] std::array<float, 3> skinAlbedo(double melanin, double hemoglobin);

/// The metres of `mesh`'s surface one unit of its texture space spans: the square root of its total surface area over
/// its total texture area, or 0 when either is 0.
[[nodiscard]] double metresPerTextureUnit(const Character::CharacterMesh& mesh);

/// The skin of the Anny body in its own texture space: the albedo of `skinAlbedo` made uneven by mottling, region
/// masks for lips, nails, the inside of the mouth and the eyes, decals over it, and a normal map of pores and
/// wrinkles. Pores, wrinkles and the finer mottling have a size on the body; each fades out where a texel grows past a
/// quarter of its size and is left out where a texel passes half of it, since a texture that coarse cannot draw it.
/// Pores the texture cannot draw roughen the skin instead, as they still scatter light. Lips, nails, the inside of
/// the mouth and the eyes are smoother than skin, as they are wet or polished.
class SkinShader final : public SurfaceShader {
public:
    /// A shader for `layers` on a body whose texture space spans `metresPerTextureUnit` metres per unit. `regions` is
    /// the skin region image the export writes (lips in red, nails in green, the inside of the mouth in blue, eyes in
    /// alpha: 255 eyeball, 170 iris, 85 socket); `seed` varies the detail noise. Fails with `INVALID_ARGUMENT` when the
    /// region image is empty, a layer lies outside [0, 1] or `metresPerTextureUnit` is not positive and finite.
    [[nodiscard]] static Common::ToolResult<std::unique_ptr<SkinShader>> create(
        const SkinLayers& layers,
        RgbaImage regions,
        std::vector<SkinDecal> decals,
        std::uint32_t seed,
        double metresPerTextureUnit);

    [[nodiscard]] SurfaceTexel shade(const std::array<float, 2>& uv, float texelSpan) const override;

private:
    SkinShader() = default;

    [[nodiscard]] double mottle(double u, double v, std::uint32_t seed, double texelMetres) const;
    [[nodiscard]] double height(double u, double v, double texelSpan) const;

    SkinLayers m_layers;
    RgbaImage m_regions;
    std::vector<SkinDecal> m_decals;
    std::uint32_t m_seed = 0;
    double m_metresPerTextureUnit = 1.0;
};

}  // namespace MakersDozen::Tools::Surface
