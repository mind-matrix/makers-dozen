#include "SprayCloud.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "Junk/Core/Aabb.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec4.h"
#include "Junk/Render/Material.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Shaders/WaterSprayVariants.h"

namespace MakersDozen::Water {

namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;
using Junk::Core::Vec2;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

namespace {

constexpr std::string_view FAMILY = "WaterSpray";
constexpr std::size_t CORNERS = 4;
/// The two triangles of a puff.
constexpr std::array<std::size_t, 6> QUAD{0, 1, 2, 2, 1, 3};
/// How much larger a puff is in the end than when it is thrown up, and for how long it comes into sight, in seconds.
constexpr float GROWTH = 2.2f;
constexpr float APPEARS_IN = 0.05f;
/// How far a puff reaches at most along its way, against its radius.
constexpr float LONGEST = 3.0f;

struct SprayVertex {
    /// The middle of the puff.
    Vec3 m_middle{};
    Vec3 m_velocity{};
    /// Which corner of the puff it is: -1 or 1 along each side.
    Vec2 m_corner{};
    /// The height of the water below the puff, and nothing.
    Vec2 m_water{};
    /// The radius of the puff, how much of what is behind it it hides, its variety and its share of its life.
    Vec4 m_puff{};
};

}  // namespace

struct SprayCloud::State {
    State(Render::ForwardRenderer& renderer, Render::SceneGraph& scene) :
            m_renderer(renderer), m_scene(scene), m_device(renderer.device()) {
    }

    ~State() {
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
    }

    State(const State&) = delete;
    State& operator=(const State&) = delete;

    [[nodiscard]] bool createLook(Rhi::TextureViewHandle ripples, Rhi::SamplerHandle sampler) {
        const std::unique_ptr<Render::MaterialShaderLibrary> library =
            Render::MaterialShaderLibrary::create(Junk::Shaders::WaterSprayVariants::sources());
        const Render::MaterialShaderVariant* const variant =
            library == nullptr ? nullptr : library->find(FAMILY, library->supportedFeatures(FAMILY));
        const std::shared_ptr<const Render::MaterialShader> shader =
            variant == nullptr ? nullptr : m_renderer.materialShader(*variant);
        if (shader == nullptr) {
            return false;
        }
        const Render::MaterialTexture texture{"ripples", ripples};
        const Render::MaterialSampler repeating{"repeating", sampler};
        const std::shared_ptr<Render::Material> material = Render::Material::create(
            m_device,
            shader,
            {.m_label = FAMILY, .m_textures = std::span(&texture, 1), .m_samplers = std::span(&repeating, 1)});
        const std::optional<Render::MaterialHandle> look = material == nullptr
                                                               ? std::nullopt
                                                               : m_renderer.addMaterial(
                                                                     material,
                                                                     {.m_alphaMode = Junk::Assets::AlphaMode::BLEND,
                                                                      .m_doubleSided = true,
                                                                      .m_use = Render::SurfaceUse::CAMERA});
        m_look = look.value_or(Render::MaterialHandle{});
        return look.has_value();
    }

    [[nodiscard]] bool createMesh() {
        std::vector<std::uint16_t> indices;
        for (std::size_t puff = 0; puff < Spray::MOST; ++puff) {
            for (const std::size_t corner : QUAD) {
                indices.push_back(static_cast<std::uint16_t>(CORNERS * puff + corner));
            }
        }
        constexpr std::size_t VERTICES = CORNERS * Spray::MOST;
        const std::span<const std::byte> bytes = std::as_bytes(std::span(indices));
        const auto vertexBuffer = m_device.createBuffer(
            {.m_label = FAMILY,
             .m_size = VERTICES * sizeof(SprayVertex),
             .m_usage = Rhi::BufferUsage::VERTEX | Rhi::BufferUsage::COPY_DST});
        const auto indexBuffer = m_device.createBuffer(
            {.m_label = FAMILY,
             .m_size = bytes.size(),
             .m_usage = Rhi::BufferUsage::INDEX | Rhi::BufferUsage::COPY_DST});
        m_vertices = vertexBuffer ? vertexBuffer.value() : Rhi::BufferHandle{};
        m_indices = indexBuffer ? indexBuffer.value() : Rhi::BufferHandle{};
        if (m_vertices.isNull() || m_indices.isNull() || !m_device.writeBuffer(m_indices, 0, bytes)) {
            return false;
        }
        const Render::MeshPrimitive primitive{
            .m_vertexBuffer = m_vertices,
            .m_vertexCount = static_cast<std::uint32_t>(VERTICES),
            .m_layout =
                {.m_stride = sizeof(SprayVertex),
                 .m_attributes =
                     {{Render::MaterialVertexInput::POSITION,
                       Rhi::VertexFormat::FLOAT32X3,
                       offsetof(SprayVertex, m_middle)},
                      {Render::MaterialVertexInput::NORMAL,
                       Rhi::VertexFormat::FLOAT32X3,
                       offsetof(SprayVertex, m_velocity)},
                      {Render::MaterialVertexInput::TEXCOORD0,
                       Rhi::VertexFormat::FLOAT32X2,
                       offsetof(SprayVertex, m_corner)},
                      {Render::MaterialVertexInput::TEXCOORD1,
                       Rhi::VertexFormat::FLOAT32X2,
                       offsetof(SprayVertex, m_water)},
                      {Render::MaterialVertexInput::COLOR0,
                       Rhi::VertexFormat::FLOAT32X4,
                       offsetof(SprayVertex, m_puff)}}},
            .m_indexBuffer = m_indices,
            .m_indexFormat = Rhi::IndexFormat::UINT16,
            .m_indexCount = static_cast<std::uint32_t>(indices.size()),
            .m_bounds = {.min = {-1.0f, -1.0f, -1.0f}, .max = {1.0f, 1.0f, 1.0f}},
            .m_material = m_look};
        const std::optional<Render::MeshHandle> mesh = m_renderer.addMesh(std::span(&primitive, 1));
        const std::optional<Render::Entity> entity = m_scene.createEntity();
        m_mesh = mesh.value_or(Render::MeshHandle{});
        m_entity = entity.value_or(Render::Entity{});
        return mesh.has_value() && entity.has_value();
    }

    [[nodiscard]] bool write(const Lake& lake, std::span<const Puff> puffs) {
        m_corners.clear();
        Junk::Core::Aabb bounds;
        for (const Puff& puff : puffs) {
            const float share = std::clamp(puff.m_age / puff.m_life, 0.0f, 1.0f);
            const float radius = puff.m_size * (1.0f + GROWTH * share);
            const float covers = std::min(puff.m_age / APPEARS_IN, 1.0f) * (1.0f - share);
            const float water = lake.at(puff.m_at.x, puff.m_at.z).m_height;
            const Vec3 reach = Vec3{radius, radius, radius} * LONGEST;
            bounds = merge(merge(bounds, puff.m_at - reach), puff.m_at + reach);
            for (const Vec2 corner : {Vec2{-1.0f, -1.0f}, Vec2{1.0f, -1.0f}, Vec2{-1.0f, 1.0f}, Vec2{1.0f, 1.0f}}) {
                m_corners.push_back(
                    {.m_middle = puff.m_at,
                     .m_velocity = puff.m_velocity,
                     .m_corner = corner,
                     .m_water = {water, 0.0f},
                     .m_puff = {radius, covers, puff.m_variety, share}});
            }
        }
        return m_device.writeBuffer(m_vertices, 0, std::as_bytes(std::span(m_corners))) &&
               m_renderer.setPrimitiveRange(
                   m_mesh, 0, {.m_count = static_cast<std::uint32_t>(QUAD.size() * puffs.size()), .m_bounds = bounds});
    }

    Render::ForwardRenderer& m_renderer;
    Render::SceneGraph& m_scene;
    Rhi::RenderDeviceInterface& m_device;
    Render::MaterialHandle m_look{};
    Rhi::BufferHandle m_vertices{};
    Rhi::BufferHandle m_indices{};
    Render::MeshHandle m_mesh{};
    Render::Entity m_entity{};
    std::vector<SprayVertex> m_corners;
    bool m_isShown = false;
};

SprayCloud::SprayCloud(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

SprayCloud::~SprayCloud() = default;

std::unique_ptr<SprayCloud> SprayCloud::create(
    Render::ForwardRenderer& renderer,
    Render::SceneGraph& scene,
    Rhi::TextureViewHandle ripples,
    Rhi::SamplerHandle sampler) {
    auto state = std::make_unique<State>(renderer, scene);
    if (!state->createLook(ripples, sampler) || !state->createMesh()) {
        return nullptr;
    }
    return std::unique_ptr<SprayCloud>(new SprayCloud(std::move(state)));
}

bool SprayCloud::show(const Lake& lake) {
    State& state = *m_state;
    const std::span<const Puff> puffs = lake.spray().puffs();
    if (puffs.empty() || !state.write(lake, puffs)) {
        hide();
        return puffs.empty();
    }
    if (!state.m_isShown) {
        state.m_scene.setComponent(state.m_entity, Render::MeshRenderer{.mesh = state.m_mesh, .material = {}});
        state.m_isShown = true;
    }
    return true;
}

void SprayCloud::hide() {
    if (m_state->m_isShown) {
        m_state->m_scene.removeComponent<Render::MeshRenderer>(m_state->m_entity);
        m_state->m_isShown = false;
    }
}

}  // namespace MakersDozen::Water
