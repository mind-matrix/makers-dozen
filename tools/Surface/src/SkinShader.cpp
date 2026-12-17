#include "MakersDozen/Tools/Surface/SkinShader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace MakersDozen::Tools::Surface {

namespace {

constexpr std::array<double, 3> BASE_REFLECTANCE{0.86, 0.71, 0.63};
constexpr std::array<double, 3> MELANIN_ABSORPTION{1.41, 1.78, 2.13};
constexpr std::array<double, 3> HEMOGLOBIN_ABSORPTION{0.05, 0.45, 0.40};
constexpr std::array<float, 3> SKIN_MIX_COLOUR{1.0f, 0.2f, 0.2f};
constexpr float SKIN_MIX_STRENGTH = 0.05f;
constexpr std::array<float, 3> NAIL_MIX_COLOUR{1.0f, 1.0f, 1.0f};
constexpr float NAIL_MIX_STRENGTH = 0.15f;
constexpr double LIP_HEMOGLOBIN_BOOST = 0.6;
constexpr std::array<float, 3> MOUTH_COLOUR{0.45f, 0.12f, 0.12f};
constexpr std::array<float, 3> EYEBALL_COLOUR{0.80f, 0.78f, 0.74f};
constexpr std::array<float, 3> IRIS_COLOUR{0.18f, 0.10f, 0.05f};
constexpr std::array<float, 3> SOCKET_COLOUR{0.35f, 0.12f, 0.12f};
constexpr float EYEBALL_THRESHOLD = 212.0f / 255.0f;
constexpr float IRIS_THRESHOLD = 127.0f / 255.0f;
constexpr float SOCKET_THRESHOLD = 42.0f / 255.0f;
constexpr double PORE_CELL_METRES = 0.0005;
constexpr std::array<double, 2> WRINKLE_CELL_METRES{0.012, 0.003};
constexpr double LEAST_TEXELS_PER_CELL = 2.0;
constexpr double FULL_TEXELS_PER_CELL = 4.0;
constexpr double NORMAL_SLOPE = 2.0;
constexpr double VALUE_NOISE_SPREAD = 0.2145;
constexpr double FACE_RELIEF_CELL_METRES = 0.003;
constexpr double FACE_RELIEF_LEAST = 0.5;
constexpr double GREY_MAX = 65535.0;
constexpr std::uint16_t FLAT_GREY = 32768;
constexpr std::uint16_t COVERED_GREY = 65535;
constexpr std::uint32_t COVERAGE_CELL_PIXELS = 32;
constexpr std::array<double, 2> MOTTLE_CELL_METRES{0.025, 0.006};
constexpr std::array<double, 2> MOTTLE_WEIGHTS{0.65, 0.35};
constexpr double MOTTLE_MELANIN = 0.6;
constexpr double MOTTLE_HEMOGLOBIN = 0.3;
constexpr std::uint32_t MELANIN_SEED_OFFSET = 0x85ebca6bu;
constexpr std::uint32_t HEMOGLOBIN_SEED_OFFSET = 0xc2b2ae35u;
constexpr double UNDRAWN_PORE_ROUGHNESS = 0.6;
constexpr float LIP_ROUGHNESS = 0.35f;
constexpr float NAIL_ROUGHNESS = 0.25f;
constexpr float MOUTH_ROUGHNESS = 0.2f;
constexpr float EYEBALL_ROUGHNESS = 0.05f;
constexpr float IRIS_ROUGHNESS = 0.05f;
constexpr float SOCKET_ROUGHNESS = 0.25f;
constexpr std::uint32_t WRINKLE_SEED_OFFSET = 0x9e3779b9u;
constexpr std::uint32_t HASH_X = 0x8da6b343u;
constexpr std::uint32_t HASH_Y = 0xd8163841u;
constexpr std::uint32_t HASH_SEED = 0xcb1ab31fu;
constexpr std::uint32_t HASH_MIX_A = 0x7feb352du;
constexpr std::uint32_t HASH_MIX_B = 0x846ca68bu;
constexpr double HASH_RANGE = 4294967295.0;
constexpr std::size_t RED = 0;
constexpr std::size_t GREEN = 1;
constexpr std::size_t BLUE = 2;
constexpr std::size_t ALPHA = 3;

using Common::ToolErrorCode;
using Common::ToolResult;

std::uint32_t hash(std::int64_t x, std::int64_t y, std::uint32_t seed) {
    std::uint32_t value =
        static_cast<std::uint32_t>(x) * HASH_X ^ static_cast<std::uint32_t>(y) * HASH_Y ^ seed * HASH_SEED;
    value ^= value >> 16;
    value *= HASH_MIX_A;
    value ^= value >> 15;
    value *= HASH_MIX_B;
    value ^= value >> 16;
    return value;
}

double lattice(std::int64_t x, std::int64_t y, std::uint32_t seed) {
    return static_cast<double>(hash(x, y, seed)) / HASH_RANGE;
}

double smooth(double t) {
    return t * t * (3.0 - 2.0 * t);
}

double valueNoise(double x, double y, std::uint32_t seed) {
    const double fx = std::floor(x);
    const double fy = std::floor(y);
    const auto ix = static_cast<std::int64_t>(fx);
    const auto iy = static_cast<std::int64_t>(fy);
    const double tx = smooth(x - fx);
    const double ty = smooth(y - fy);
    const double top = lattice(ix, iy, seed) + (lattice(ix + 1, iy, seed) - lattice(ix, iy, seed)) * tx;
    const double bottom = lattice(ix, iy + 1, seed) + (lattice(ix + 1, iy + 1, seed) - lattice(ix, iy + 1, seed)) * tx;
    return top + (bottom - top) * ty;
}

float mix(float from, float to, float amount) {
    return from + (to - from) * amount;
}

std::array<float, 3> mix(const std::array<float, 3>& from, const std::array<float, 3>& to, float amount) {
    std::array<float, 3> result{};
    for (std::size_t channel = 0; channel < result.size(); ++channel) {
        result[channel] = from[channel] + (to[channel] - from[channel]) * amount;
    }
    return result;
}

bool inUnitRange(double value) {
    return value >= 0.0 && value <= 1.0;
}

bool positiveAndFinite(double value) {
    return value > 0.0 && std::isfinite(value);
}

bool emptyImage(const GreyImage& image) {
    return image.m_width == 0 || image.m_height == 0 ||
           image.m_pixels.size() != static_cast<std::size_t>(image.m_width) * image.m_height;
}

double drawable(double cellMetres, double texelMetres) {
    const double texels = cellMetres / texelMetres;
    return std::clamp((texels - LEAST_TEXELS_PER_CELL) / (FULL_TEXELS_PER_CELL - LEAST_TEXELS_PER_CELL), 0.0, 1.0);
}

GreyImage coverageOf(const GreyImage& face) {
    GreyImage coverage{
        .m_width = (face.m_width + COVERAGE_CELL_PIXELS - 1) / COVERAGE_CELL_PIXELS,
        .m_height = (face.m_height + COVERAGE_CELL_PIXELS - 1) / COVERAGE_CELL_PIXELS,
        .m_pixels = {}};
    coverage.m_pixels.assign(static_cast<std::size_t>(coverage.m_width) * coverage.m_height, 0);
    for (std::uint32_t row = 0; row < face.m_height; ++row) {
        for (std::uint32_t column = 0; column < face.m_width; ++column) {
            if (face.m_pixels[static_cast<std::size_t>(row) * face.m_width + column] != FLAT_GREY) {
                coverage.m_pixels
                    [static_cast<std::size_t>(row / COVERAGE_CELL_PIXELS) * coverage.m_width +
                     column / COVERAGE_CELL_PIXELS] = COVERED_GREY;
            }
        }
    }
    return coverage;
}

double triangleArea(const std::array<double, 3>& a, const std::array<double, 3>& b) {
    const std::array<double, 3> cross{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    return 0.5 * std::sqrt(cross[0] * cross[0] + cross[1] * cross[1] + cross[2] * cross[2]);
}

}  // namespace

double metresPerTextureUnit(const Character::CharacterMesh& mesh) {
    double surfaceArea = 0.0;
    double textureArea = 0.0;
    for (std::size_t corner = 0; corner + 2 < mesh.m_indices.size(); corner += 3) {
        const Character::MeshVertex& a = mesh.m_vertices[mesh.m_indices[corner]];
        const Character::MeshVertex& b = mesh.m_vertices[mesh.m_indices[corner + 1]];
        const Character::MeshVertex& c = mesh.m_vertices[mesh.m_indices[corner + 2]];
        std::array<double, 3> ab{};
        std::array<double, 3> ac{};
        for (std::size_t axis = 0; axis < 3; ++axis) {
            ab[axis] = static_cast<double>(b.m_position[axis]) - static_cast<double>(a.m_position[axis]);
            ac[axis] = static_cast<double>(c.m_position[axis]) - static_cast<double>(a.m_position[axis]);
        }
        surfaceArea += triangleArea(ab, ac);
        const std::array<double, 3> uvAb{
            static_cast<double>(b.m_uv[0]) - static_cast<double>(a.m_uv[0]),
            static_cast<double>(b.m_uv[1]) - static_cast<double>(a.m_uv[1]),
            0.0};
        const std::array<double, 3> uvAc{
            static_cast<double>(c.m_uv[0]) - static_cast<double>(a.m_uv[0]),
            static_cast<double>(c.m_uv[1]) - static_cast<double>(a.m_uv[1]),
            0.0};
        textureArea += triangleArea(uvAb, uvAc);
    }
    if (!(textureArea > 0.0)) {
        return 0.0;
    }
    return std::sqrt(surfaceArea / textureArea);
}

std::array<float, 3> skinAlbedo(double melanin, double hemoglobin) {
    std::array<float, 3> albedo{};
    for (std::size_t channel = 0; channel < albedo.size(); ++channel) {
        const double absorbed = melanin * MELANIN_ABSORPTION[channel] + hemoglobin * HEMOGLOBIN_ABSORPTION[channel];
        albedo[channel] = static_cast<float>(BASE_REFLECTANCE[channel] * std::exp(-absorbed));
    }
    return albedo;
}

ToolResult<std::unique_ptr<SkinShader>> SkinShader::create(
    const SkinLayers& layers,
    RgbaImage regions,
    std::vector<SkinDecal> decals,
    const SkinRelief& relief,
    std::uint32_t seed,
    double metresPerTextureUnit) {
    if (!positiveAndFinite(metresPerTextureUnit)) {
        return Common::toolFailure<std::unique_ptr<SkinShader>>(
            ToolErrorCode::INVALID_ARGUMENT, "the skin's texture scale must be positive and finite");
    }
    if (regions.m_width == 0 || regions.m_height == 0) {
        return Common::toolFailure<std::unique_ptr<SkinShader>>(
            ToolErrorCode::INVALID_ARGUMENT, "the skin region image is empty");
    }
    if (!inUnitRange(layers.m_melanin) || !inUnitRange(layers.m_hemoglobin) || !inUnitRange(layers.m_pores) ||
        !inUnitRange(layers.m_mottling) || !inUnitRange(layers.m_wrinkles) || !inUnitRange(layers.m_roughness)) {
        return Common::toolFailure<std::unique_ptr<SkinShader>>(
            ToolErrorCode::INVALID_ARGUMENT, "skin layers must lie in [0, 1]");
    }
    if ((relief.m_face != nullptr && (emptyImage(*relief.m_face) || !positiveAndFinite(relief.m_faceHeight))) ||
        (relief.m_pores != nullptr && (emptyImage(*relief.m_pores) || !positiveAndFinite(relief.m_poreTileMetres)))) {
        return Common::toolFailure<std::unique_ptr<SkinShader>>(
            ToolErrorCode::INVALID_ARGUMENT, "a skin relief image is empty or its size is not positive and finite");
    }
    std::unique_ptr<SkinShader> shader(new SkinShader());
    if (relief.m_pores != nullptr) {
        double sum = 0.0;
        double squares = 0.0;
        for (const std::uint16_t value : relief.m_pores->m_pixels) {
            const double grey = static_cast<double>(value) / GREY_MAX;
            sum += grey;
            squares += grey * grey;
        }
        const auto count = static_cast<double>(relief.m_pores->m_pixels.size());
        const double mean = sum / count;
        const double spread = std::sqrt(std::max(squares / count - mean * mean, 0.0));
        if (!(spread > 0.0)) {
            return Common::toolFailure<std::unique_ptr<SkinShader>>(
                ToolErrorCode::INVALID_ARGUMENT, "the pore tile is flat");
        }
        shader->m_poreScale = VALUE_NOISE_SPREAD / spread;
    }
    shader->m_layers = layers;
    shader->m_regions = std::move(regions);
    shader->m_decals = std::move(decals);
    shader->m_relief = relief;
    if (relief.m_face != nullptr) {
        shader->m_faceCoverage = coverageOf(*relief.m_face);
    }
    shader->m_seed = seed;
    shader->m_metresPerTextureUnit = metresPerTextureUnit;
    return ToolResult<std::unique_ptr<SkinShader>>::success(std::move(shader));
}

double SkinShader::mottle(double u, double v, std::uint32_t seed, double texelMetres) const {
    double value = 0.0;
    for (std::size_t scale = 0; scale < MOTTLE_CELL_METRES.size(); ++scale) {
        const double frequency = m_metresPerTextureUnit / MOTTLE_CELL_METRES[scale];
        value += MOTTLE_WEIGHTS[scale] * drawable(MOTTLE_CELL_METRES[scale], texelMetres) *
                 (valueNoise(u * frequency, v * frequency, seed) - 0.5);
    }
    return value;
}

double SkinShader::height(double u, double v, double texelSpan) const {
    const double texelMetres = texelSpan * m_metresPerTextureUnit;
    double value = 0.0;
    const double pores = m_layers.m_pores * drawable(PORE_CELL_METRES, texelMetres);
    if (pores > 0.0) {
        value += pores * poreHeight(u, v);
    }
    const double measured = m_relief.m_face != nullptr ? sampleGrey(m_faceCoverage, u, v, false) : 0.0;
    const double wrinkles = m_layers.m_wrinkles * (1.0 - measured) *
                            drawable(std::min(WRINKLE_CELL_METRES[0], WRINKLE_CELL_METRES[1]), texelMetres);
    if (wrinkles > 0.0) {
        const double wrinkleU = m_metresPerTextureUnit / WRINKLE_CELL_METRES[0];
        const double wrinkleV = m_metresPerTextureUnit / WRINKLE_CELL_METRES[1];
        value += wrinkles * (valueNoise(u * wrinkleU, v * wrinkleV, m_seed + WRINKLE_SEED_OFFSET) - 0.5);
    }
    return value;
}

double SkinShader::poreHeight(double u, double v) const {
    if (m_relief.m_pores == nullptr) {
        const double frequency = m_metresPerTextureUnit / PORE_CELL_METRES;
        return valueNoise(u * frequency, v * frequency, m_seed) - 0.5;
    }
    const double repeats = m_metresPerTextureUnit / m_relief.m_poreTileMetres;
    return sampleGrey(*m_relief.m_pores, u * repeats, v * repeats, true) * m_poreScale;
}

double SkinShader::faceHeight(double u, double v) const {
    return (sampleGrey(*m_relief.m_face, u, v, false) - 0.5) * 2.0 * m_relief.m_faceHeight;
}

SurfaceTexel SkinShader::shade(const std::array<float, 2>& uv, float texelSpan) const {
    const Colour region = sampleBilinear(m_regions, uv[0], uv[1]);
    const auto nearestX = std::min(
        static_cast<std::uint32_t>(std::clamp(uv[0], 0.0f, 1.0f) * static_cast<float>(m_regions.m_width)),
        m_regions.m_width - 1);
    const auto nearestY = std::min(
        static_cast<std::uint32_t>(std::clamp(uv[1], 0.0f, 1.0f) * static_cast<float>(m_regions.m_height)),
        m_regions.m_height - 1);
    const float eye = pixel(m_regions, nearestX, nearestY)[ALPHA];

    const double texelMetres = static_cast<double>(texelSpan) * m_metresPerTextureUnit;
    const double melanin = std::clamp(
        m_layers.m_melanin * (1.0 + MOTTLE_MELANIN * m_layers.m_mottling *
                                        mottle(uv[0], uv[1], m_seed + MELANIN_SEED_OFFSET, texelMetres)),
        0.0,
        1.0);
    const double hemoglobin = std::clamp(
        m_layers.m_hemoglobin + LIP_HEMOGLOBIN_BOOST * region[RED] +
            MOTTLE_HEMOGLOBIN * m_layers.m_mottling *
                mottle(uv[0], uv[1], m_seed + HEMOGLOBIN_SEED_OFFSET, texelMetres),
        0.0,
        1.0);
    std::array<float, 3> colour = skinAlbedo(melanin, hemoglobin);
    const double undrawnPores =
        UNDRAWN_PORE_ROUGHNESS * m_layers.m_pores * (1.0 - drawable(PORE_CELL_METRES, texelMetres));
    auto roughness =
        static_cast<float>(std::sqrt(m_layers.m_roughness * m_layers.m_roughness + undrawnPores * undrawnPores));
    roughness = mix(roughness, LIP_ROUGHNESS, region[RED]);
    roughness = mix(roughness, NAIL_ROUGHNESS, region[GREEN]);
    roughness = mix(roughness, MOUTH_ROUGHNESS, region[BLUE]);
    colour = mix(colour, SKIN_MIX_COLOUR, SKIN_MIX_STRENGTH);
    colour = mix(colour, NAIL_MIX_COLOUR, NAIL_MIX_STRENGTH * region[GREEN]);
    colour = mix(colour, MOUTH_COLOUR, region[BLUE]);
    float detail = (1.0f - region[GREEN]) * (1.0f - region[BLUE]);
    if (eye >= SOCKET_THRESHOLD) {
        colour = eye >= EYEBALL_THRESHOLD ? EYEBALL_COLOUR : (eye >= IRIS_THRESHOLD ? IRIS_COLOUR : SOCKET_COLOUR);
        roughness =
            eye >= EYEBALL_THRESHOLD ? EYEBALL_ROUGHNESS : (eye >= IRIS_THRESHOLD ? IRIS_ROUGHNESS : SOCKET_ROUGHNESS);
        detail = 0.0f;
    }
    for (const SkinDecal& decal : m_decals) {
        const double localU = (uv[0] - decal.m_center[0]) / decal.m_size[0] + 0.5;
        const double localV = (uv[1] - decal.m_center[1]) / decal.m_size[1] + 0.5;
        if (!inUnitRange(localU) || !inUnitRange(localV)) {
            continue;
        }
        const Colour image = sampleBilinear(decal.m_image, static_cast<float>(localU), static_cast<float>(localV));
        const std::array<float, 3> linear{
            srgbToLinear(image[RED]), srgbToLinear(image[GREEN]), srgbToLinear(image[BLUE])};
        colour = mix(colour, linear, image[ALPHA] * static_cast<float>(decal.m_opacity));
    }

    SurfaceTexel texel;
    texel.m_baseColour = colour;
    texel.m_roughness = std::min(roughness, 1.0f);
    if (detail > 0.0f) {
        const double span = texelSpan;
        const double u = uv[0];
        const double v = uv[1];
        double slopeU = (height(u + span, v, span) - height(u - span, v, span)) * 0.5 * NORMAL_SLOPE * detail;
        double slopeV = (height(u, v + span, span) - height(u, v - span, span)) * 0.5 * NORMAL_SLOPE * detail;
        if (m_relief.m_face != nullptr) {
            const double relief = (FACE_RELIEF_LEAST + (1.0 - FACE_RELIEF_LEAST) * m_layers.m_wrinkles) * detail *
                                  drawable(FACE_RELIEF_CELL_METRES, texelMetres) / (2.0 * span);
            slopeU += (faceHeight(u + span, v) - faceHeight(u - span, v)) * relief;
            slopeV += (faceHeight(u, v + span) - faceHeight(u, v - span)) * relief;
        }
        const double length = std::sqrt(slopeU * slopeU + slopeV * slopeV + 1.0);
        texel.m_normal = {
            static_cast<float>(-slopeU / length),
            static_cast<float>(slopeV / length),
            static_cast<float>(1.0 / length)};
    }
    return texel;
}

}  // namespace MakersDozen::Tools::Surface
