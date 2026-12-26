#include "MakersDozen/Creator/ItemModel.h"

#include <algorithm>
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

Vec3 directionOf(const std::array<std::int8_t, 4>& packed) {
    return Vec3{static_cast<float>(packed[0]), static_cast<float>(packed[1]), static_cast<float>(packed[2])} *
           (1.0f / 127.0f);
}

/// Sets the first three of `packed` to `direction`.
void pack(const Vec3& direction, std::array<std::int8_t, 4>& packed) {
    const Vec3 unit = normalize(direction) * 127.0f;
    packed[0] = static_cast<std::int8_t>(std::lround(unit.x));
    packed[1] = static_cast<std::int8_t>(std::lround(unit.y));
    packed[2] = static_cast<std::int8_t>(std::lround(unit.z));
}

ItemSurface surfaceOf(std::span<const Item::Vertex> vertices) {
    ItemSurface surface;
    for (const Item::Vertex& vertex : vertices) {
        surface.m_positions.push_back(vertex.m_position);
        surface.m_normals.push_back(directionOf(vertex.m_normal));
        surface.m_tangents.push_back(directionOf(vertex.m_tangent));
    }
    return surface;
}

ItemShape shapeOf(const Item& item) {
    return ItemShape(
        surfaceOf(item.vertices()),
        {surfaceOf(item.openVertices(Opening::WHOLE)),
         surfaceOf(item.openVertices(Opening::LEFT)),
         surfaceOf(item.openVertices(Opening::RIGHT))});
}

}  // namespace

struct ItemModel::State {
    State(Render::ForwardRenderer& renderer, Render::SceneGraph& scene, const Item& item) :
            m_renderer(renderer),
            m_scene(scene),
            m_vertices(item.vertices().begin(), item.vertices().end()),
            m_shape(shapeOf(item)) {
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
        const std::array levels{std::vector<std::uint32_t>(item.triangles().begin(), item.triangles().end())};
        const std::array parts{GpuMesh::Part{.m_material = m_look}};
        m_mesh = GpuMesh::create(m_renderer, "item", layoutOf(), std::as_bytes(std::span(m_vertices)), levels, parts);
        const std::optional<Render::Entity> entity = m_scene.createEntity({}, {});
        m_entity = entity.value_or(Render::Entity{});
        return m_mesh != nullptr && entity.has_value() && m_scene.setComponent(m_entity, m_mesh->drawing());
    }

    [[nodiscard]] bool tint(const Vec3& tint) {
        return static_cast<bool>(m_material->setParameter("tint", Vec4::fromVec3(tint, 1.0f))) &&
               static_cast<bool>(m_material->upload());
    }

    void open(const ItemMoment& moment) {
        const bool isMoving = std::ranges::any_of(moment.m_open, [](float open) { return open > 0.0f && open < 1.0f; });
        if (moment.m_open == m_open && !isMoving) {
            return;
        }
        m_open = moment.m_open;
        ItemSurface surface = m_shape.closed();
        m_shape.open(surface, m_open, moment.m_arms);
        for (std::size_t at = 0; at < m_vertices.size(); ++at) {
            m_vertices[at].m_position = surface.m_positions[at];
            pack(surface.m_normals[at], m_vertices[at].m_normal);
            pack(surface.m_tangents[at], m_vertices[at].m_tangent);
        }
        m_mesh->writeVertices(std::as_bytes(std::span(m_vertices)));
    }

    Render::ForwardRenderer& m_renderer;
    Render::SceneGraph& m_scene;
    std::unique_ptr<GpuTexture> m_colours;
    std::unique_ptr<GpuTexture> m_detail;
    Rhi::SamplerHandle m_sampler{};
    std::shared_ptr<Render::Material> m_material;
    Render::MaterialHandle m_look{};
    std::vector<Item::Vertex> m_vertices;
    ItemShape m_shape;
    OpenShares m_open{};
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
    auto state = std::make_unique<State>(renderer, scene, item);
    if (!state->createPictures(item, texelsFor(tier)) || !state->createLook(library) || !state->createMesh(item)) {
        JUNK_LOG_ERROR(TAG, "createItemModelFailed: reason=device");
        return nullptr;
    }
    return std::unique_ptr<ItemModel>(new ItemModel(std::move(state)));
}

void ItemModel::show(const ItemMoment& moment) {
    m_state->m_scene.setLocalTransform(m_state->m_entity, moment.m_place);
    m_state->open(moment);
}

void ItemModel::setTint(const Vec3& tint) {
    static_cast<void>(m_state->tint(tint));
}

}  // namespace MakersDozen::Creator
