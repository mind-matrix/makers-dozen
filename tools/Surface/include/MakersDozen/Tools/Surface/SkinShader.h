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
    /// Pore detail: in the roughness everywhere, so the skin's sheen does not change where its texture gets finer, and
    /// in the normal map too where the texture is fine enough to draw pores.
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

/// Skin relief measured from a scan, laid over the procedural detail. Both images must outlive the shader.
struct SkinRelief {
    /// The face's wrinkles and folds as height over the body's texture space: grey 32768 is flat, white stands for
    /// `m_faceHeight` texture units above the surface and black for as far below it. Pixels of exactly 32768 lie
    /// outside the measured face; within about 32 pixels of any other pixel the measured relief takes the place of the
    /// procedural wrinkles. Null to leave the face to the procedural detail.
    const GreyImage* m_face = nullptr;
    double m_faceHeight = 0.002;
    /// A tile of pore height, pits dark, that repeats every `m_poreTileMetres` metres on the body in place of the
    /// procedural pores, its spread matched to theirs. Null to keep the procedural pores.
    const GreyImage* m_pores = nullptr;
    double m_poreTileMetres = 0.0242;
};

/// The skin's albedo in linear light for `melanin` and `hemoglobin`, each in [0, 1]: a pale base reflectance
/// attenuated by the two chromophores' absorption, Beer-Lambert style, so one control spans the range of skin tones.
[[nodiscard]] std::array<float, 3> skinAlbedo(double melanin, double hemoglobin);

/// The metres of `mesh`'s surface one unit of its texture space spans: the square root of its total surface area over
/// its total texture area, or 0 when either is 0.
[[nodiscard]] double metresPerTextureUnit(const Character::CharacterMesh& mesh);

/// The skin of the Anny body in its own texture space: the albedo of `skinAlbedo` made uneven by mottling, region
/// masks for lips, nails, the inside of the mouth and the eyes, decals over it, and a normal map of pores, wrinkles
/// and the face's measured relief. Pores, wrinkles, the face's relief and the finer mottling have a size on the body;
/// each fades out where a texel grows past a quarter of its size and is left out where a texel passes half of it,
/// since a texture that coarse cannot draw it. The face's relief shows at half strength at no wrinkles and at full
/// strength at full wrinkles. Pores the texture cannot draw roughen the skin instead, as they still scatter light.
/// Lips, nails, the inside of the mouth and the eyes are smoother than skin, as they are wet or polished.
class SkinShader final : public SurfaceShader {
public:
    /// A shader for `layers` on a body whose texture space spans `metresPerTextureUnit` metres per unit. `regions` is
    /// the skin region image the export writes (lips in red, nails in green, the inside of the mouth in blue, eyes in
    /// alpha: 255 the eye's back, 170 its front, 85 the socket; both sides of the eye are white here, and `paintEyes`
    /// draws the iris and pupil); `seed` varies the detail noise. Fails with `INVALID_ARGUMENT` when the
    /// region image is empty, a layer lies outside [0, 1], `metresPerTextureUnit` is not positive and finite, a relief
    /// image is empty, the pore tile is flat or a relief size is not positive and finite.
    [[nodiscard]] static Common::ToolResult<std::unique_ptr<SkinShader>> create(
        const SkinLayers& layers,
        RgbaImage regions,
        std::vector<SkinDecal> decals,
        const SkinRelief& relief,
        std::uint32_t seed,
        double metresPerTextureUnit);

    [[nodiscard]] SurfaceTexel shade(const std::array<float, 2>& uv, float texelSpan) const override;

private:
    SkinShader() = default;

    [[nodiscard]] double mottle(double u, double v, std::uint32_t seed, double texelMetres) const;
    [[nodiscard]] double height(double u, double v, double texelSpan) const;
    [[nodiscard]] double poreHeight(double u, double v) const;
    [[nodiscard]] double faceHeight(double u, double v) const;

    SkinLayers m_layers;
    RgbaImage m_regions;
    std::vector<SkinDecal> m_decals;
    SkinRelief m_relief;
    GreyImage m_faceCoverage;
    double m_poreScale = 0.0;
    std::uint32_t m_seed = 0;
    double m_metresPerTextureUnit = 1.0;
};

}  // namespace MakersDozen::Tools::Surface
