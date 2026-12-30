#include "MakersDozen/Water/WaterSurface.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Log.h"
#include "Junk/Core/Mat4.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec4.h"
#include "Junk/Render/Material.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Shaders/WaterSurfaceLeanVariants.h"
#include "Junk/Shaders/WaterSurfaceVariants.h"
#include "RippleTexture.h"
#include "SprayCloud.h"

namespace MakersDozen::Water {

namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;
using Junk::Core::Mat4;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec2;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

namespace {

constexpr std::string_view TAG = "Water";
constexpr std::string_view LABEL = "water";
/// How far the surface reaches, and how far its innermost ring is from its middle, in metres.
constexpr float REACH = 420.0f;
constexpr float INNERMOST = 0.30f;
/// How high above the water its middle is from which on the surface grows with the height, in metres, and how much it
/// grows at most.
constexpr float GROWS_FROM = 25.0f;
constexpr float LARGEST = 7.0f;
/// How far waves lift it at most.
constexpr float HIGHEST = 4.0f;
/// The height in metres of a wake that a texel can hold, and the least and the greatest half width of a hull.
constexpr float HIGHEST_WAKE = 0.45f;
constexpr float LEAST_WIDTH = -0.5f;
constexpr float WIDEST_HULL = 1.5f;
/// Each texel of a hull holds the widths at four heights.
constexpr std::size_t TEXEL_HEIGHTS = 4;
constexpr std::size_t HULL_ROWS = HullOpening::HEIGHTS / TEXEL_HEIGHTS;

/// How finely the surface is made: how many corners each of its rings has, and how many rings.
struct Fineness {
    std::uint32_t m_sides = 128;
    std::uint32_t m_rings = 88;
};

Fineness finenessOf(Render::QualityTier tier) {
    return tier == Render::QualityTier::LOW ? Fineness{.m_sides = 72, .m_rings = 56} : Fineness{};
}

/// A texture with its view.
struct Image {
    Rhi::TextureHandle m_texture{};
    Rhi::TextureViewHandle m_view{};
};

std::uint8_t texelOf(float share) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(share, 0.0f, 1.0f) * 255.0f));
}

/// The rows of the matrix that takes the world to the space of what is at `place`, then `more`.
Mat4 readingOf(const Transform& place, const Vec4& more) {
    const Quat back = conjugate(place.rotation);
    const Vec3 middle = rotate(back, place.translation);
    const Vec3 x = rotate(back, Vec3{1.0f, 0.0f, 0.0f});
    const Vec3 y = rotate(back, Vec3{0.0f, 1.0f, 0.0f});
    const Vec3 z = rotate(back, Vec3{0.0f, 0.0f, 1.0f});
    return {{Vec4{x.x, y.x, z.x, -middle.x}, Vec4{x.y, y.y, z.y, -middle.y}, Vec4{x.z, y.z, z.z, -middle.z}, more}};
}

}  // namespace

struct WaterSurface::State {
    using HullTexels =
        std::array<std::array<std::array<std::uint8_t, TEXEL_HEIGHTS>, HullOpening::PLACES>, HULL_ROWS * MOST_OPENINGS>;

    State(Render::ForwardRenderer& renderer, Render::SceneGraph& scene) :
            m_renderer(renderer), m_scene(scene), m_device(renderer.device()) {
    }

    ~State() {
        m_spray.reset();
        if (!m_entity.isNull()) {
            m_scene.destroyEntity(m_entity);
        }
        if (!m_mesh.isNull()) {
            m_renderer.removeMesh(m_mesh);
        }
        if (!m_look.isNull()) {
            m_renderer.removeMaterial(m_look);
        }
        for (const Rhi::BufferHandle buffer : {m_vertices, m_indices}) {
            if (!buffer.isNull()) {
                m_device.release(buffer);
            }
        }
        for (const Image& image : {m_ripples, m_wakes, m_hulls}) {
            if (!image.m_view.isNull()) {
                m_device.release(image.m_view);
            }
            if (!image.m_texture.isNull()) {
                m_device.release(image.m_texture);
            }
        }
        for (const Rhi::SamplerHandle sampler : {m_repeating, m_clamping}) {
            if (!sampler.isNull()) {
                m_device.release(sampler);
            }
        }
    }

    State(const State&) = delete;
    State& operator=(const State&) = delete;

    [[nodiscard]] bool createImage(Image& image, Rhi::TextureFormat format, Vec2 size, std::uint32_t levels) {
        const auto texture = m_device.createTexture(
            {.m_label = LABEL,
             .m_size = {.m_width = static_cast<std::uint32_t>(size.x), .m_height = static_cast<std::uint32_t>(size.y)},
             .m_format = format,
             .m_usage = Rhi::TextureUsage::TEXTURE_BINDING | Rhi::TextureUsage::COPY_DST,
             .m_mipLevelCount = levels});
        if (!texture) {
            return false;
        }
        image.m_texture = texture.value();
        const auto view = m_device.createTextureView(image.m_texture, {.m_label = LABEL});
        image.m_view = view ? view.value() : Rhi::TextureViewHandle{};
        return !image.m_view.isNull();
    }

    [[nodiscard]] bool write(
        const Image& image,
        std::span<const std::byte> bytes,
        std::uint32_t width,
        std::uint32_t height,
        std::uint32_t level = 0) {
        return static_cast<bool>(m_device.writeTexture(
            {.m_texture = image.m_texture, .m_mipLevel = level},
            bytes,
            {.m_bytesPerRow = static_cast<std::uint32_t>(bytes.size() / height), .m_rowsPerImage = height},
            {.m_width = width, .m_height = height}));
    }

    [[nodiscard]] Rhi::SamplerHandle createSampler(Rhi::AddressMode mode) {
        const auto sampler = m_device.createSampler(
            {.m_label = LABEL,
             .m_addressModeU = mode,
             .m_addressModeV = mode,
             .m_magFilter = Rhi::FilterMode::LINEAR,
             .m_minFilter = Rhi::FilterMode::LINEAR,
             .m_mipmapFilter = Rhi::FilterMode::LINEAR});
        return sampler ? sampler.value() : Rhi::SamplerHandle{};
    }

    [[nodiscard]] bool createImages() {
        constexpr auto SIDE = static_cast<float>(RippleTexture::SIDE);
        constexpr auto MAP = static_cast<float>(WakeMap::SIDE);
        m_repeating = createSampler(Rhi::AddressMode::REPEAT);
        m_clamping = createSampler(Rhi::AddressMode::CLAMP_TO_EDGE);
        if (m_repeating.isNull() || m_clamping.isNull() ||
            !createImage(m_ripples, Rhi::TextureFormat::RGBA8_UNORM, {SIDE, SIDE}, RippleTexture::LEVELS) ||
            !createImage(m_wakes, Rhi::TextureFormat::RG8_UNORM, {MAP, MAP}, 1) ||
            !createImage(
                m_hulls,
                Rhi::TextureFormat::RGBA8_UNORM,
                {static_cast<float>(HullOpening::PLACES), static_cast<float>(HULL_ROWS * MOST_OPENINGS)},
                1)) {
            return false;
        }
        const RippleTexture ripples;
        for (std::uint32_t level = 0; level < RippleTexture::LEVELS; ++level) {
            const auto side = static_cast<std::uint32_t>(RippleTexture::SIDE >> level);
            if (!write(m_ripples, std::as_bytes(std::span(ripples.level(level))), side, side, level)) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] bool createLook(Render::QualityTier tier) {
        const bool isLean = tier == Render::QualityTier::LOW;
        const std::string_view family = isLean ? "WaterSurfaceLean" : "WaterSurface";
        const std::unique_ptr<Render::MaterialShaderLibrary> library = Render::MaterialShaderLibrary::create(
            isLean ? Junk::Shaders::WaterSurfaceLeanVariants::sources()
                   : Junk::Shaders::WaterSurfaceVariants::sources());
        const Render::MaterialShaderVariant* const variant =
            library == nullptr ? nullptr : library->find(family, library->supportedFeatures(family));
        const std::shared_ptr<const Render::MaterialShader> shader =
            variant == nullptr ? nullptr : m_renderer.materialShader(*variant);
        if (shader == nullptr) {
            return false;
        }
        const std::array textures{
            Render::MaterialTexture{"ripples", m_ripples.m_view},
            Render::MaterialTexture{"wakes", m_wakes.m_view},
            Render::MaterialTexture{"hulls", m_hulls.m_view}};
        const std::array samplers{
            Render::MaterialSampler{"repeating", m_repeating}, Render::MaterialSampler{"clamping", m_clamping}};
        m_material = Render::Material::create(
            m_device, shader, {.m_label = family, .m_textures = textures, .m_samplers = samplers});
        const std::optional<Render::MaterialHandle> look =
            m_material == nullptr ? std::nullopt
                                  : m_renderer.addMaterial(m_material, {.m_use = Render::SurfaceUse::CAMERA});
        m_look = look.value_or(Render::MaterialHandle{});
        return look.has_value();
    }

    [[nodiscard]] Rhi::BufferHandle upload(std::span<const std::byte> bytes, Rhi::BufferUsage usage) {
        const auto buffer = m_device.createBuffer(
            {.m_label = LABEL, .m_size = bytes.size(), .m_usage = usage | Rhi::BufferUsage::COPY_DST});
        return buffer && m_device.writeBuffer(buffer.value(), 0, bytes) ? buffer.value() : Rhi::BufferHandle{};
    }

    /// Rings around the middle, each further from the last one than that was from the one before it.
    [[nodiscard]] bool createMesh(const Fineness& fineness) {
        std::vector<Vec3> corners{{}};
        std::vector<std::uint32_t> indices;
        const float growth = std::pow(REACH / INNERMOST, 1.0f / static_cast<float>(fineness.m_rings - 1));
        float radius = INNERMOST;
        for (std::uint32_t ring = 0; ring < fineness.m_rings; ++ring) {
            const auto row = static_cast<std::uint32_t>(corners.size());
            for (std::uint32_t side = 0; side < fineness.m_sides; ++side) {
                const float angle = 2.0f * std::numbers::pi_v<float> *
                                    (static_cast<float>(side) + 0.5f * static_cast<float>(ring % 2)) /
                                    static_cast<float>(fineness.m_sides);
                corners.push_back({radius * std::sin(angle), 0.0f, radius * std::cos(angle)});
                const std::uint32_t next = (side + 1) % fineness.m_sides;
                if (ring == 0) {
                    indices.insert(indices.end(), {0, row + side, row + next});
                    continue;
                }
                const std::uint32_t inner = row - fineness.m_sides;
                if (ring % 2 == 1) {
                    indices.insert(indices.end(), {inner + side, row + side, inner + next});
                    indices.insert(indices.end(), {inner + next, row + side, row + next});
                } else {
                    indices.insert(indices.end(), {inner + side, row + side, row + next});
                    indices.insert(indices.end(), {inner + side, row + next, inner + next});
                }
            }
            radius *= growth;
        }
        m_vertices = upload(std::as_bytes(std::span(corners)), Rhi::BufferUsage::VERTEX);
        m_indices = upload(std::as_bytes(std::span(indices)), Rhi::BufferUsage::INDEX);
        if (m_vertices.isNull() || m_indices.isNull()) {
            return false;
        }
        const Render::MeshPrimitive primitive{
            .m_vertexBuffer = m_vertices,
            .m_vertexCount = static_cast<std::uint32_t>(corners.size()),
            .m_layout =
                {.m_stride = sizeof(Vec3),
                 .m_attributes = {{Render::MaterialVertexInput::POSITION, Rhi::VertexFormat::FLOAT32X3, 0}}},
            .m_indexBuffer = m_indices,
            .m_indexFormat = Rhi::IndexFormat::UINT32,
            .m_indexCount = static_cast<std::uint32_t>(indices.size()),
            .m_bounds = {.min = {-REACH, -HIGHEST, -REACH}, .max = {REACH, HIGHEST, REACH}},
            .m_material = m_look};
        const std::optional<Render::MeshHandle> mesh = m_renderer.addMesh(std::span(&primitive, 1));
        const std::optional<Render::Entity> entity = m_scene.createEntity();
        m_mesh = mesh.value_or(Render::MeshHandle{});
        m_entity = entity.value_or(Render::Entity{});
        return mesh.has_value() && entity.has_value();
    }

    [[nodiscard]] bool writeWakes(const WakeMap& wakes) {
        const std::span<const WakeMap::Cell> cells = wakes.cells();
        m_texels.resize(cells.size());
        std::ranges::transform(cells, m_texels.begin(), [](const WakeMap::Cell& cell) {
            const float root = std::sqrt(std::abs(cell.m_height) / HIGHEST_WAKE);
            return std::array{texelOf(0.5f + 0.5f * std::copysign(root, cell.m_height)), texelOf(cell.m_foam)};
        });
        constexpr auto SIDE = static_cast<std::uint32_t>(WakeMap::SIDE);
        return write(m_wakes, std::as_bytes(std::span(m_texels)), SIDE, SIDE);
    }

    [[nodiscard]] bool writeOpenings(std::span<const HullOpening> openings) {
        HullTexels texels{};
        bool isSet = true;
        for (std::size_t index = 0; index < openings.size(); ++index) {
            const HullOpening& opening = openings[index];
            for (std::size_t place = 0; place < HullOpening::PLACES; ++place) {
                for (std::size_t height = 0; height < HullOpening::HEIGHTS; ++height) {
                    const float share =
                        (opening.m_halfWidths[place][height] - LEAST_WIDTH) / (WIDEST_HULL - LEAST_WIDTH);
                    texels[HULL_ROWS * index + height / TEXEL_HEIGHTS][place][height % TEXEL_HEIGHTS] = texelOf(share);
                }
            }
            const Vec4 box{
                opening.m_rear,
                1.0f / std::max(opening.m_front - opening.m_rear, 1.0e-3f),
                opening.m_bottom,
                1.0f / std::max(opening.m_top - opening.m_bottom, 1.0e-3f)};
            isSet = isSet && m_material->setParameter("hull" + std::to_string(index), readingOf(opening.m_place, box));
        }
        if (texels != m_openings) {
            m_openings = texels;
            isSet = isSet && write(
                                 m_hulls,
                                 std::as_bytes(std::span(texels)),
                                 static_cast<std::uint32_t>(HullOpening::PLACES),
                                 static_cast<std::uint32_t>(texels.size()));
        }
        return isSet;
    }

    [[nodiscard]] bool writeMirrors(std::span<const HullMirror> mirrors) {
        bool isSet = true;
        for (std::size_t index = 0; index < mirrors.size(); ++index) {
            const HullMirror& mirror = mirrors[index];
            const std::string name = "mirror" + std::to_string(index);
            const Vec4 oval{
                0.5f * (mirror.m_rear + mirror.m_front),
                2.0f / std::max(mirror.m_front - mirror.m_rear, 1.0e-3f),
                1.0f / std::max(mirror.m_halfWidth, 1.0e-3f),
                mirror.m_top};
            isSet = isSet && m_material->setParameter(name, readingOf(mirror.m_place, oval)) &&
                    m_material->setParameter(name + "Colour", Vec4::fromVec3(mirror.m_colour, 0.0f));
            for (std::size_t sail = 0; sail < HullMirror::SAILS; ++sail) {
                const MirroredSail& cloth = mirror.m_sails[sail];
                const auto& [first, second, third] = cloth.m_corners;
                const Vec3& colour = cloth.m_colour;
                isSet = isSet && m_material->setParameter(
                                     name + "Sail" + std::to_string(sail),
                                     Mat4{
                                         {Vec4::fromVec3(first, colour.x),
                                          Vec4::fromVec3(second - first, colour.y),
                                          Vec4::fromVec3(third - first, colour.z),
                                          Vec4{}}});
            }
        }
        return isSet;
    }

    Render::ForwardRenderer& m_renderer;
    Render::SceneGraph& m_scene;
    Rhi::RenderDeviceInterface& m_device;
    Image m_ripples{};
    Image m_wakes{};
    Image m_hulls{};
    Rhi::SamplerHandle m_repeating{};
    Rhi::SamplerHandle m_clamping{};
    std::shared_ptr<Render::Material> m_material;
    Render::MaterialHandle m_look{};
    Rhi::BufferHandle m_vertices{};
    Rhi::BufferHandle m_indices{};
    Render::MeshHandle m_mesh{};
    Render::Entity m_entity{};
    std::unique_ptr<SprayCloud> m_spray;
    bool m_isShown = false;
    WaterLook m_waterLook{};
    /// The wakes as the texture holds them, and the `Lake::revision` that they are from.
    std::vector<std::array<std::uint8_t, 2>> m_texels;
    std::optional<unsigned> m_revision;
    HullTexels m_openings{};
};

WaterSurface::WaterSurface(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

WaterSurface::~WaterSurface() = default;

std::unique_ptr<WaterSurface>
WaterSurface::create(Render::ForwardRenderer& renderer, Render::SceneGraph& scene, Render::QualityTier tier) {
    auto state = std::make_unique<State>(renderer, scene);
    if (state->createImages()) {
        state->m_spray = SprayCloud::create(renderer, scene, state->m_ripples.m_view, state->m_repeating);
    }
    if (state->m_spray == nullptr || !state->createLook(tier) || !state->createMesh(finenessOf(tier))) {
        JUNK_LOG_ERROR(TAG, "createWaterFailed: reason=device");
        return nullptr;
    }
    return std::unique_ptr<WaterSurface>(new WaterSurface(std::move(state)));
}

void WaterSurface::setLook(const WaterLook& look) {
    m_state->m_waterLook = look;
}

void WaterSurface::show(bool isShown) {
    State& state = *m_state;
    state.m_isShown = isShown;
    if (isShown) {
        state.m_scene.setComponent(state.m_entity, Render::MeshRenderer{.mesh = state.m_mesh, .material = {}});
    } else {
        state.m_scene.removeComponent<Render::MeshRenderer>(state.m_entity);
        state.m_spray->hide();
    }
}

bool WaterSurface::update(
    const Lake& lake,
    const Vec3& middle,
    std::span<const HullOpening> openings,
    std::span<const HullMirror> mirrors) {
    State& state = *m_state;
    const std::span<const HullOpening> cut = openings.first(std::min(openings.size(), MOST_OPENINGS));
    const float size = std::clamp(middle.y / GROWS_FROM, 1.0f, LARGEST);
    state.m_scene.setLocalTransform(
        state.m_entity, {.translation = {middle.x, 0.0f, middle.z}, .scale = {size, 1.0f, size}});
    bool isDrawn = true;
    if (state.m_revision != lake.revision()) {
        state.m_revision = lake.revision();
        isDrawn = state.writeWakes(lake.wakes());
    }
    const std::span<const HullMirror> seen = mirrors.first(std::min(mirrors.size(), MOST_MIRRORS));
    isDrawn = (!state.m_isShown || state.m_spray->show(lake)) && isDrawn;
    isDrawn = state.writeOpenings(cut) && state.writeMirrors(seen) && isDrawn;
    const auto set = [&](std::string_view name, const Vec4& value) {
        isDrawn = state.m_material->setParameter(name, value) && isDrawn;
    };
    const std::array<Vec4, WaveField::TRAINS> trains = lake.waves().trains(lake.seconds());
    for (std::size_t index = 0; index < trains.size(); ++index) {
        set("train" + std::to_string(index), trains[index]);
    }
    const Vec3& centre = lake.wakes().middle();
    const Vec3 wind = lake.weather().m_wind;
    set("deep", Vec4::fromVec3(state.m_waterLook.m_deep, state.m_waterLook.m_ripples));
    set("crests", Vec4::fromVec3(state.m_waterLook.m_crests, lake.waves().height()));
    set("window", {centre.x, centre.z, WakeMap::WIDTH, HIGHEST_WAKE});
    set("weather", {wind.x, wind.z, std::fmod(lake.seconds(), 3600.0f), size});
    set("counts", {static_cast<float>(cut.size()), static_cast<float>(seen.size()), state.m_waterLook.m_haze, 0.0f});
    if (!isDrawn || !state.m_material->upload()) {
        JUNK_LOG_ERROR(TAG, "updateWaterFailed: reason=device");
        return false;
    }
    return true;
}

}  // namespace MakersDozen::Water
