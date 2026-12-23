#include "MakersDozen/Creator/StudioLight.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

#include "Junk/Assets/Rgbm.h"
#include "Junk/Core/Cubemap.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/SphericalHarmonics.h"
#include "Junk/Rhi/Formats.h"
#include "Junk/Rhi/Texture.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr float PI = std::numbers::pi_v<float>;
constexpr std::uint32_t FACE_SIZE = 128;
constexpr std::uint32_t LEVELS = 6;
constexpr std::uint32_t SAMPLES = 48;
constexpr std::uint32_t HARMONICS_SIZE = 24;
constexpr float SCALE = 24.0f;
constexpr std::uint32_t TEXEL_BYTES = 4;

/// A lamp behind a square of white cloth.
struct Softbox {
    Vec3 m_towards{};
    /// Half its width and height, as tangents seen from the subject.
    float m_halfWidth = 0.5f;
    float m_halfHeight = 0.5f;
    Vec3 m_light{};
};

const std::array<Softbox, 5>& softboxes() {
    static const std::array<Softbox, 5> BOXES{{
        {normalize(Vec3{-0.62f, 0.62f, 0.72f}), 0.42f, 0.52f, Vec3{12.5f, 11.8f, 10.9f}},
        {normalize(Vec3{0.95f, 0.12f, 0.55f}), 0.50f, 0.85f, Vec3{1.55f, 1.70f, 1.95f}},
        {normalize(Vec3{-0.85f, 0.30f, -0.85f}), 0.16f, 0.95f, Vec3{6.2f, 6.8f, 7.8f}},
        {normalize(Vec3{0.90f, 0.35f, -0.75f}), 0.16f, 0.95f, Vec3{8.8f, 7.9f, 6.8f}},
        {normalize(Vec3{0.05f, 1.0f, -0.10f}), 0.70f, 0.45f, Vec3{2.2f, 2.2f, 2.2f}},
    }};
    return BOXES;
}

float edge(float distance, float softness) {
    const float t = std::clamp(0.5f - distance / softness, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// The direction to sample `index` of `SAMPLES` of the highlight around `normal` for `roughness`, and its weight.
struct Sample {
    Vec3 m_direction{};
    float m_weight = 0.0f;
};

Sample
highlightSample(std::uint32_t index, const Vec3& normal, const Vec3& tangent, const Vec3& bitangent, float roughness) {
    std::uint32_t bits = index;
    float reversed = 0.0f;
    for (float digit = 0.5f; bits != 0; bits >>= 1u, digit *= 0.5f) {
        reversed += static_cast<float>(bits & 1u) * digit;
    }
    const float turn = 2.0f * PI * (static_cast<float>(index) + 0.5f) / static_cast<float>(SAMPLES);
    const float alpha = roughness * roughness;
    const float cosine = std::sqrt((1.0f - reversed) / (1.0f + (alpha * alpha - 1.0f) * reversed));
    const float sine = std::sqrt(std::max(1.0f - cosine * cosine, 0.0f));
    const Vec3 half = tangent * (sine * std::cos(turn)) + bitangent * (sine * std::sin(turn)) + normal * cosine;
    const Vec3 direction = half * (2.0f * dot(normal, half)) - normal;
    return {.m_direction = direction, .m_weight = std::max(dot(normal, direction), 0.0f)};
}

Vec3 blurredRadiance(const Vec3& normal, float roughness) {
    if (roughness <= 0.0f) {
        return studioRadiance(normal);
    }
    const Vec3 helper = std::abs(normal.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 tangent = normalize(cross(helper, normal));
    const Vec3 bitangent = cross(normal, tangent);
    Vec3 sum;
    float weights = 0.0f;
    for (std::uint32_t index = 0; index < SAMPLES; ++index) {
        const Sample sample = highlightSample(index, normal, tangent, bitangent, roughness);
        if (sample.m_weight > 0.0f) {
            sum = sum + studioRadiance(normalize(sample.m_direction)) * sample.m_weight;
            weights += sample.m_weight;
        }
    }
    return sum * (1.0f / std::max(weights, 1.0e-4f));
}

Junk::Render::ProbeRadiance studioHarmonics() {
    Junk::Render::ProbeRadiance radiance{};
    const float cell = 2.0f / static_cast<float>(HARMONICS_SIZE);
    for (std::uint32_t face = 0; face < Junk::Core::CUBEMAP_FACES; ++face) {
        for (std::uint32_t row = 0; row < HARMONICS_SIZE; ++row) {
            for (std::uint32_t column = 0; column < HARMONICS_SIZE; ++column) {
                const float u = (static_cast<float>(column) + 0.5f) / static_cast<float>(HARMONICS_SIZE);
                const float v = (static_cast<float>(row) + 0.5f) / static_cast<float>(HARMONICS_SIZE);
                const Vec3 direction = Junk::Core::cubemapDirection(face, u, v);
                const float s = u * 2.0f - 1.0f;
                const float t = v * 2.0f - 1.0f;
                const float solid = cell * cell / std::pow(1.0f + s * s + t * t, 1.5f);
                const Vec3 light = studioRadiance(direction) * solid;
                const auto basis = Junk::Core::shBasisL2(direction);
                for (std::size_t index = 0; index < basis.size(); ++index) {
                    radiance[index] = radiance[index] + Junk::Core::Vec4::fromVec3(light * basis[index], 0.0f);
                }
            }
        }
    }
    return radiance;
}

}  // namespace

Vec3 studioRadiance(const Vec3& direction) {
    const float up = direction.y * 0.5f + 0.5f;
    Vec3 light = Vec3{0.115f, 0.112f, 0.115f} * (1.0f - up) + Vec3{0.200f, 0.208f, 0.225f} * up;
    for (const Softbox& box : softboxes()) {
        const float ahead = dot(direction, box.m_towards);
        if (ahead <= 0.05f) {
            continue;
        }
        const Vec3 across = normalize(cross(Vec3{0.0f, 1.0f, 0.02f}, box.m_towards));
        const Vec3 upwards = cross(box.m_towards, across);
        const float x = std::abs(dot(direction, across) / ahead) - box.m_halfWidth;
        const float y = std::abs(dot(direction, upwards) / ahead) - box.m_halfHeight;
        const float glow = 0.72f + 0.28f * std::clamp(-std::max(x, y) / box.m_halfWidth, 0.0f, 1.0f);
        light = light + box.m_light * (edge(x, 0.10f) * edge(y, 0.10f) * glow);
    }
    return light;
}

StudioLight::StudioLight(Junk::Rhi::RenderDeviceInterface& device) : m_device(device) {
}

StudioLight::~StudioLight() {
    if (!m_environment.m_cubemap.isNull()) {
        m_device.release(m_environment.m_cubemap);
    }
    if (!m_texture.isNull()) {
        m_device.release(m_texture);
    }
}

std::unique_ptr<StudioLight> StudioLight::create(Junk::Rhi::RenderDeviceInterface& device) {
    std::unique_ptr<StudioLight> studio(new StudioLight(device));
    const auto texture = device.createTexture(
        {.m_label = "creatorStudio",
         .m_size = {.m_width = FACE_SIZE, .m_height = FACE_SIZE, .m_depthOrArrayLayers = Junk::Core::CUBEMAP_FACES},
         .m_format = Junk::Rhi::TextureFormat::RGBA8_UNORM,
         .m_usage = Junk::Rhi::TextureUsage::TEXTURE_BINDING | Junk::Rhi::TextureUsage::COPY_DST,
         .m_mipLevelCount = LEVELS});
    if (!texture) {
        JUNK_LOG_ERROR(TAG, "createStudioFailed: reason=texture");
        return nullptr;
    }
    studio->m_texture = texture.value();
    std::vector<std::byte> texels;
    for (std::uint32_t level = 0; level < LEVELS; ++level) {
        const std::uint32_t size = FACE_SIZE >> level;
        const float roughness = static_cast<float>(level) / static_cast<float>(LEVELS - 1);
        for (std::uint32_t face = 0; face < Junk::Core::CUBEMAP_FACES; ++face) {
            texels.clear();
            for (std::uint32_t row = 0; row < size; ++row) {
                for (std::uint32_t column = 0; column < size; ++column) {
                    const float u = (static_cast<float>(column) + 0.5f) / static_cast<float>(size);
                    const float v = (static_cast<float>(row) + 0.5f) / static_cast<float>(size);
                    const Vec3 light = blurredRadiance(Junk::Core::cubemapDirection(face, u, v), roughness);
                    const std::array<std::byte, 4> texel = Junk::Assets::encodeRgbm(light * (1.0f / SCALE));
                    texels.insert(texels.end(), texel.begin(), texel.end());
                }
            }
            const auto written = device.writeTexture(
                {.m_texture = studio->m_texture, .m_mipLevel = level, .m_origin = {.m_z = face}},
                texels,
                {.m_bytesPerRow = size * TEXEL_BYTES, .m_rowsPerImage = size},
                {.m_width = size, .m_height = size});
            if (!written) {
                JUNK_LOG_ERROR(TAG, "createStudioFailed: reason=write, level=", level);
                return nullptr;
            }
        }
    }
    const auto view = device.createTextureView(
        studio->m_texture, {.m_label = "creatorStudio", .m_dimension = Junk::Rhi::TextureViewDimension::CUBE});
    if (!view) {
        JUNK_LOG_ERROR(TAG, "createStudioFailed: reason=view");
        return nullptr;
    }
    studio->m_environment = Junk::Render::Environment{
        .m_cubemap = view.value(), .m_levelCount = LEVELS, .m_scale = SCALE, .m_radiance = studioHarmonics()};
    return studio;
}

const Junk::Render::Environment& StudioLight::environment() const noexcept {
    return m_environment;
}

}  // namespace MakersDozen::Creator
