#include "MakersDozen/Creator/HoldGuides.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

#include "GpuResources.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Core/Vec4.h"

namespace MakersDozen::Creator {

namespace {

namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

constexpr std::string_view TAG = "Creator";
constexpr std::string_view FAMILY = "CreatorGuide";
constexpr std::size_t KINDS = 4;
/// How bright each kind is, and how large next to a point.
constexpr std::array<Vec4, KINDS> COLOURS{
    Vec4{0.05f, 0.55f, 1.6f, 1.0f},
    Vec4{1.9f, 0.75f, 0.05f, 1.0f},
    Vec4{0.1f, 1.9f, 0.25f, 1.0f},
    Vec4{1.9f, 0.08f, 0.5f, 1.0f}};
constexpr std::array<float, KINDS> SIZES{1.0f, 1.15f, 1.9f, 1.6f};
/// Of a point, in metres.
constexpr float BALL = 0.0115f;
constexpr float LONG_ARM = 0.070f;
constexpr float SHORT_ARM = 0.038f;
constexpr float ARM_WIDTH = 0.0052f;
constexpr int ROUND = 12;
constexpr int RINGS = 6;

struct Vertex {
    Vec3 m_position{};
    Vec3 m_normal{};
};

struct Shape {
    std::vector<Vertex> m_vertices;
    std::vector<std::uint32_t> m_triangles;

    /// Adds a surface of `rings` rings of `ROUND` places. `at` says where the place `spoke` of `ring` is.
    template <typename Place>
    void add(int rings, const Place& at) {
        const auto first = static_cast<std::uint32_t>(m_vertices.size());
        for (int ring = 0; ring < rings; ++ring) {
            for (int spoke = 0; spoke < ROUND; ++spoke) {
                m_vertices.push_back(at(ring, 2.0f * std::numbers::pi_v<float> * static_cast<float>(spoke) / ROUND));
            }
        }
        for (int ring = 0; ring + 1 < rings; ++ring) {
            for (int spoke = 0; spoke < ROUND; ++spoke) {
                const auto corner = [&](int up, int around) {
                    return first + static_cast<std::uint32_t>((ring + up) * ROUND + (spoke + around) % ROUND);
                };
                m_triangles.insert(
                    m_triangles.end(),
                    {corner(0, 0), corner(0, 1), corner(1, 0), corner(1, 0), corner(0, 1), corner(1, 1)});
            }
        }
    }
};

Shape markShape() {
    Shape shape;
    shape.add(RINGS + 1, [](int ring, float turn) {
        const float fall = std::numbers::pi_v<float> * static_cast<float>(ring) / RINGS;
        const Vec3 way{std::sin(fall) * std::cos(turn), std::cos(fall), std::sin(fall) * std::sin(turn)};
        return Vertex{.m_position = way * BALL, .m_normal = way};
    });
    const auto addArm = [&](const Vec3& along, const Vec3& side, float length) {
        const Vec3 other = cross(along, side);
        shape.add(2, [&](int ring, float turn) {
            const Vec3 way = side * std::cos(turn) + other * std::sin(turn);
            const float width = ring == 0 ? ARM_WIDTH : ARM_WIDTH * 0.25f;
            return Vertex{.m_position = along * (ring == 0 ? 0.0f : length) + way * width, .m_normal = way};
        });
    };
    addArm({0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f}, LONG_ARM);
    addArm({0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, SHORT_ARM);
    return shape;
}

Render::MeshVertexLayout layoutOf() {
    using Input = Render::MaterialVertexInput;
    using Format = Rhi::VertexFormat;
    return {
        .m_stride = sizeof(Vertex),
        .m_attributes = {
            {Input::POSITION, Format::FLOAT32X3, offsetof(Vertex, m_position)},
            {Input::NORMAL, Format::FLOAT32X3, offsetof(Vertex, m_normal)}}};
}

}  // namespace

struct HoldGuides::State {
    struct Look {
        std::shared_ptr<Render::Material> m_material;
        Render::MaterialHandle m_handle{};
        std::unique_ptr<GpuMesh> m_mesh;
        std::vector<Render::Entity> m_entities;
    };

    State(Render::ForwardRenderer& renderer, Render::SceneGraph& scene) : m_renderer(renderer), m_scene(scene) {
    }

    ~State() {
        for (Look& look : m_looks) {
            keep(look, 0);
            look.m_mesh.reset();
            if (!look.m_handle.isNull()) {
                m_renderer.removeMaterial(look.m_handle);
            }
        }
    }

    State(const State&) = delete;
    State& operator=(const State&) = delete;

    [[nodiscard]] bool create(const Render::MaterialShaderLibrary& library) {
        const Render::MaterialShaderVariant* const variant = library.find(FAMILY, library.supportedFeatures(FAMILY));
        const std::shared_ptr<const Render::MaterialShader> shader =
            variant == nullptr ? nullptr : m_renderer.materialShader(*variant);
        if (shader == nullptr) {
            return false;
        }
        const Shape shape = markShape();
        const std::array levels{shape.m_triangles};
        for (std::size_t kind = 0; kind < KINDS; ++kind) {
            Look& look = m_looks[kind];
            look.m_material = Render::Material::create(m_renderer.device(), shader, {.m_label = "guide"});
            if (look.m_material == nullptr || !look.m_material->setParameter("colour", COLOURS[kind]) ||
                !look.m_material->upload()) {
                return false;
            }
            const std::optional<Render::MaterialHandle> handle =
                m_renderer.addMaterial(look.m_material, {.m_doubleSided = true, .m_use = Render::SurfaceUse::CAMERA});
            if (!handle.has_value()) {
                return false;
            }
            look.m_handle = *handle;
            const std::array parts{GpuMesh::Part{.m_material = look.m_handle}};
            look.m_mesh = GpuMesh::create(
                m_renderer, "guide", layoutOf(), std::as_bytes(std::span(shape.m_vertices)), levels, parts);
            if (look.m_mesh == nullptr) {
                return false;
            }
        }
        return true;
    }

    /// Has `count` marks of the kind of `look` in the scene.
    void keep(Look& look, std::size_t count) {
        while (look.m_entities.size() > count) {
            m_scene.destroyEntity(look.m_entities.back());
            look.m_entities.pop_back();
        }
        while (look.m_entities.size() < count) {
            const std::optional<Render::Entity> entity = m_scene.createEntity({}, {});
            if (!entity.has_value()) {
                return;
            }
            look.m_entities.push_back(*entity);
            m_scene.setComponent(*entity, look.m_mesh->drawing());
        }
    }

    Render::ForwardRenderer& m_renderer;
    Render::SceneGraph& m_scene;
    std::array<Look, KINDS> m_looks;
};

HoldGuides::HoldGuides(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

HoldGuides::~HoldGuides() = default;

std::unique_ptr<HoldGuides> HoldGuides::create(
    Render::ForwardRenderer& renderer,
    const Render::MaterialShaderLibrary& library,
    Render::SceneGraph& scene) {
    auto state = std::make_unique<State>(renderer, scene);
    if (!state->create(library)) {
        JUNK_LOG_ERROR(TAG, "createHoldGuidesFailed: reason=device");
        return nullptr;
    }
    return std::unique_ptr<HoldGuides>(new HoldGuides(std::move(state)));
}

void HoldGuides::show(std::span<const Mark> marks) {
    for (std::size_t kind = 0; kind < KINDS; ++kind) {
        State::Look& look = m_state->m_looks[kind];
        std::vector<Transform> places;
        for (const Mark& mark : marks) {
            if (static_cast<std::size_t>(mark.m_kind) == kind) {
                Transform place = mark.m_place;
                place.scale = place.scale * SIZES[kind];
                places.push_back(place);
            }
        }
        m_state->keep(look, places.size());
        for (std::size_t at = 0; at < look.m_entities.size(); ++at) {
            m_state->m_scene.setLocalTransform(look.m_entities[at], places[at]);
        }
    }
}

}  // namespace MakersDozen::Creator
