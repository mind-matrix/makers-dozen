#include "MakersDozen/Creator/ItemModel.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "GpuResources.h"
#include "Junk/Core/Log.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "SurfaceMaps.h"

namespace MakersDozen::Creator {
namespace {

namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

constexpr std::string_view TAG = "Creator";
constexpr std::string_view FAMILY = "CreatorItem";

Render::MeshVertexLayout layoutOf() {
    using Input = Render::MaterialVertexInput;
    using Format = Rhi::VertexFormat;
    return {
        .m_stride = sizeof(Item::Vertex),
        .m_attributes = {
            {Input::POSITION, Format::FLOAT32X3, offsetof(Item::Vertex, m_position)},
            {Input::NORMAL, Format::SNORM8X4, offsetof(Item::Vertex, m_normal)},
            {Input::TANGENT, Format::SNORM8X4, offsetof(Item::Vertex, m_tangent)},
            {Input::TEXCOORD0, Format::UNORM16X2, offsetof(Item::Vertex, m_uv)}}};
}

std::uint32_t texelsFor(Render::QualityTier tier) {
    return tier == Render::QualityTier::LOW ? 512 : 1024;
}

template <std::size_t N>
std::array<std::int8_t, N>
mixed(const std::array<std::int8_t, N>& from, const std::array<std::int8_t, N>& to, float share) {
    std::array<std::int8_t, N> made{};
    for (std::size_t axis = 0; axis < N; ++axis) {
        const float value = std::lerp(static_cast<float>(from[axis]), static_cast<float>(to[axis]), share);
        made[axis] = static_cast<std::int8_t>(std::lround(value));
    }
    return made;
}

}  // namespace

struct ItemModel::State {
    State(Render::ForwardRenderer& renderer, Render::SceneGraph& scene) : m_renderer(renderer), m_scene(scene) {
    }

    ~State() {
        if (!m_entity.isNull()) {
            m_scene.destroyEntity(m_entity);
        }
        m_mesh.reset();
        if (m_material != nullptr) {
            m_renderer.removeMaterial(m_look);
        }
        if (!m_sampler.isNull()) {
            m_renderer.device().release(m_sampler);
        }
    }

    State(const State&) = delete;
    State& operator=(const State&) = delete;

    [[nodiscard]] bool createPictures(const Item& item, std::uint32_t texels) {
        const auto read = [&](Item::Picture picture, bool isColour) {
            return decodeImage(item.picture(picture), texels, isColour);
        };
        const std::optional<ColourImage> colours = read(Item::Picture::COLOURS, true);
        std::optional<ColourImage> normals = read(Item::Picture::NORMALS, false);
        const std::optional<ColourImage> finish = read(Item::Picture::FINISH, false);
        const std::optional<ColourImage> detail =
            normals.has_value() && finish.has_value() ? detailImage(std::move(*normals), *finish) : std::nullopt;
        if (!colours.has_value() || !detail.has_value()) {
            return false;
        }
        m_colours = GpuTexture::create(m_renderer.device(), "item", *colours, GpuTexture::Kind::COLOUR);
        m_detail = GpuTexture::create(m_renderer.device(), "item", *detail, GpuTexture::Kind::VALUES);
        const auto sampler = m_renderer.device().createSampler(
            {.m_label = "item",
             .m_magFilter = Rhi::FilterMode::LINEAR,
             .m_minFilter = Rhi::FilterMode::LINEAR,
             .m_mipmapFilter = Rhi::FilterMode::LINEAR,
             .m_maxAnisotropy = 4});
        if (sampler) {
            m_sampler = sampler.value();
        }
        return m_colours != nullptr && m_detail != nullptr && sampler;
    }

    [[nodiscard]] bool createLook(const Render::MaterialShaderLibrary& library) {
        const Render::MaterialShaderVariant* const variant = library.find(FAMILY, library.supportedFeatures(FAMILY));
        const std::shared_ptr<const Render::MaterialShader> shader =
            variant == nullptr ? nullptr : m_renderer.materialShader(*variant);
        if (shader == nullptr) {
            return false;
        }
        const std::array textures{
            Render::MaterialTexture{"albedoTexture", m_colours->view()},
            Render::MaterialTexture{"detailTexture", m_detail->view()}};
        const std::array samplers{Render::MaterialSampler{"itemSampler", m_sampler}};
        m_material = Render::Material::create(
            m_renderer.device(), shader, {.m_label = "item", .m_textures = textures, .m_samplers = samplers});
        const std::optional<Render::MaterialHandle> look =
            m_material == nullptr ? std::nullopt : m_renderer.addMaterial(m_material, {.m_doubleSided = true});
        m_look = look.value_or(Render::MaterialHandle{});
        return look.has_value() && tint({1.0f, 1.0f, 1.0f});
    }

    [[nodiscard]] bool createMesh(const Item& item) {
        m_closed.assign(item.vertices().begin(), item.vertices().end());
        m_opened.assign(item.openVertices().begin(), item.openVertices().end());
        const std::array levels{std::vector<std::uint32_t>(item.triangles().begin(), item.triangles().end())};
        const std::array parts{GpuMesh::Part{.m_material = m_look}};
        m_mesh = GpuMesh::create(m_renderer, "item", layoutOf(), std::as_bytes(std::span(m_closed)), levels, parts);
        const std::optional<Render::Entity> entity = m_scene.createEntity({}, {});
        m_entity = entity.value_or(Render::Entity{});
        return m_mesh != nullptr && entity.has_value() && m_scene.setComponent(m_entity, m_mesh->drawing());
    }

    [[nodiscard]] bool tint(const Vec3& tint) {
        return static_cast<bool>(m_material->setParameter("tint", Vec4::fromVec3(tint, 1.0f))) &&
               static_cast<bool>(m_material->upload());
    }

    void open(float share) {
        if (m_opened.empty() || share == m_openShare) {
            return;
        }
        m_openShare = share;
        std::vector<Item::Vertex> vertices = m_closed;
        for (std::size_t at = 0; at < vertices.size(); ++at) {
            Item::Vertex& vertex = vertices[at];
            vertex.m_position = vertex.m_position + (m_opened[at].m_position - vertex.m_position) * share;
            vertex.m_normal = mixed(vertex.m_normal, m_opened[at].m_normal, share);
            vertex.m_tangent = mixed(vertex.m_tangent, m_opened[at].m_tangent, share);
        }
        m_mesh->writeVertices(std::as_bytes(std::span(vertices)));
    }

    Render::ForwardRenderer& m_renderer;
    Render::SceneGraph& m_scene;
    std::unique_ptr<GpuTexture> m_colours;
    std::unique_ptr<GpuTexture> m_detail;
    Rhi::SamplerHandle m_sampler{};
    std::shared_ptr<Render::Material> m_material;
    Render::MaterialHandle m_look{};
    std::vector<Item::Vertex> m_closed;
    std::vector<Item::Vertex> m_opened;
    float m_openShare = 0.0f;
    std::unique_ptr<GpuMesh> m_mesh;
    Render::Entity m_entity{};
};

ItemModel::ItemModel(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

ItemModel::~ItemModel() = default;

std::unique_ptr<ItemModel> ItemModel::create(
    Render::ForwardRenderer& renderer,
    const Render::MaterialShaderLibrary& library,
    Render::SceneGraph& scene,
    const Item& item,
    Render::QualityTier tier) {
    auto state = std::make_unique<State>(renderer, scene);
    if (!state->createPictures(item, texelsFor(tier)) || !state->createLook(library) || !state->createMesh(item)) {
        JUNK_LOG_ERROR(TAG, "createItemModelFailed: reason=device");
        return nullptr;
    }
    return std::unique_ptr<ItemModel>(new ItemModel(std::move(state)));
}

void ItemModel::setPlace(const Junk::Core::Transform& place) {
    m_state->m_scene.setLocalTransform(m_state->m_entity, place);
}

void ItemModel::setOpen(float share) {
    m_state->open(share);
}

void ItemModel::setTint(const Vec3& tint) {
    static_cast<void>(m_state->tint(tint));
}

}  // namespace MakersDozen::Creator
