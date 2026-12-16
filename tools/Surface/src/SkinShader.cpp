#include "MakersDozen/Tools/Surface/SkinShader.h"

#include <algorithm>
#include <cmath>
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
constexpr double PORE_TEXELS_PER_CELL = 2.0;
constexpr std::array<double, 2> WRINKLE_CYCLES{40.0, 160.0};
constexpr double WRINKLE_TEXELS_PER_CELL = 4.0;
constexpr double NORMAL_SLOPE = 2.0;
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

}  // namespace

std::array<float, 3> skinAlbedo(double melanin, double hemoglobin) {
    std::array<float, 3> albedo{};
    for (std::size_t channel = 0; channel < albedo.size(); ++channel) {
        const double absorbed = melanin * MELANIN_ABSORPTION[channel] + hemoglobin * HEMOGLOBIN_ABSORPTION[channel];
        albedo[channel] = static_cast<float>(BASE_REFLECTANCE[channel] * std::exp(-absorbed));
    }
    return albedo;
}

ToolResult<std::unique_ptr<SkinShader>>
SkinShader::create(const SkinLayers& layers, RgbaImage regions, std::vector<SkinDecal> decals, std::uint32_t seed) {
    if (regions.m_width == 0 || regions.m_height == 0) {
        return Common::toolFailure<std::unique_ptr<SkinShader>>(
            ToolErrorCode::INVALID_ARGUMENT, "the skin region image is empty");
    }
    if (!inUnitRange(layers.m_melanin) || !inUnitRange(layers.m_hemoglobin) || !inUnitRange(layers.m_pores) ||
        !inUnitRange(layers.m_wrinkles)) {
        return Common::toolFailure<std::unique_ptr<SkinShader>>(
            ToolErrorCode::INVALID_ARGUMENT, "skin layers must lie in [0, 1]");
    }
    std::unique_ptr<SkinShader> shader(new SkinShader());
    shader->m_layers = layers;
    shader->m_regions = std::move(regions);
    shader->m_decals = std::move(decals);
    shader->m_seed = seed;
    return ToolResult<std::unique_ptr<SkinShader>>::success(std::move(shader));
}

double SkinShader::height(double u, double v, double texelSpan) const {
    const double poreFrequency = 1.0 / (PORE_TEXELS_PER_CELL * texelSpan);
    double value = m_layers.m_pores * (valueNoise(u * poreFrequency, v * poreFrequency, m_seed) - 0.5);
    const double finest = 1.0 / (WRINKLE_TEXELS_PER_CELL * texelSpan);
    const double wrinkleU = std::min(WRINKLE_CYCLES[0], finest);
    const double wrinkleV = std::min(WRINKLE_CYCLES[1], finest);
    value += m_layers.m_wrinkles * (valueNoise(u * wrinkleU, v * wrinkleV, m_seed + WRINKLE_SEED_OFFSET) - 0.5);
    return value;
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

    const double hemoglobin = std::min(1.0, m_layers.m_hemoglobin + LIP_HEMOGLOBIN_BOOST * region[RED]);
    std::array<float, 3> colour = skinAlbedo(m_layers.m_melanin, hemoglobin);
    colour = mix(colour, SKIN_MIX_COLOUR, SKIN_MIX_STRENGTH);
    colour = mix(colour, NAIL_MIX_COLOUR, NAIL_MIX_STRENGTH * region[GREEN]);
    colour = mix(colour, MOUTH_COLOUR, region[BLUE]);
    float detail = (1.0f - region[GREEN]) * (1.0f - region[BLUE]);
    if (eye >= SOCKET_THRESHOLD) {
        colour = eye >= EYEBALL_THRESHOLD ? EYEBALL_COLOUR : (eye >= IRIS_THRESHOLD ? IRIS_COLOUR : SOCKET_COLOUR);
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
    if (detail > 0.0f) {
        const double span = texelSpan;
        const double u = uv[0];
        const double v = uv[1];
        const double slopeU = (height(u + span, v, span) - height(u - span, v, span)) * 0.5 * NORMAL_SLOPE * detail;
        const double slopeV = (height(u, v + span, span) - height(u, v - span, span)) * 0.5 * NORMAL_SLOPE * detail;
        const double length = std::sqrt(slopeU * slopeU + slopeV * slopeV + 1.0);
        texel.m_normal = {
            static_cast<float>(-slopeU / length),
            static_cast<float>(slopeV / length),
            static_cast<float>(1.0 / length)};
    }
    return texel;
}

}  // namespace MakersDozen::Tools::Surface
