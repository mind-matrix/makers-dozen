#include "MakersDozen/Creator/Studio.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "GpuResources.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec4.h"
#include "Junk/Render/Light.h"
#include "Junk/Render/Material.h"
#include "Junk/Render/MeshRenderer.h"
#include "MakersDozen/Creator/StudioLight.h"
#include "Turns.h"

namespace MakersDozen::Creator {

namespace {

namespace Render = Junk::Render;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

constexpr std::string_view TAG = "Creator";
constexpr float ROOM_RADIUS = 24.0f;
constexpr std::uint32_t ROOM_SIDES = 48;
constexpr std::uint32_t ROOM_RINGS = 12;
/// How far behind what the camera looks at shadows still fall, in metres: at most, at least, and as a share of how far
/// away the camera is. From close up neither the floor nor the far side of an arm that is stretched out is seen.
constexpr float SHADOW_REACH = 1.5f;
constexpr float LEAST_SHADOW_REACH = 0.55f;
constexpr float SHADOW_REACH_SHARE = 0.6f;
constexpr float ENVIRONMENT_SHARE = 0.62f;

struct RoomVertex {
    Vec3 m_position{};
    Vec3 m_normal{};
};

/// A directional light of the studio: where it shines from when the camera is at yaw 0, and its light.
struct Lamp {
    Vec3 m_from{};
    Vec3 m_colour{};
    float m_intensity = 0.0f;
    bool m_shadows = false;
    /// How far it follows the camera around, from 0 to 1.
    float m_follows = 1.0f;
};

constexpr std::array<Lamp, 3> LAMPS{{
    {.m_from = {-0.62f, 0.66f, 0.74f}, .m_colour = {1.0f, 0.955f, 0.90f}, .m_intensity = 3.1f, .m_shadows = true},
    {.m_from = {0.88f, 0.42f, -0.72f}, .m_colour = {0.80f, 0.90f, 1.0f}, .m_intensity = 2.6f},
    {.m_from = {-0.80f, 0.55f, -0.85f}, .m_colour = {1.0f, 0.93f, 0.86f}, .m_intensity = 1.7f},
}};

struct RoomMesh {
    std::vector<RoomVertex> m_vertices{};
    std::vector<std::uint32_t> m_indices{};
};

/// A floor of `ROOM_RADIUS` with a dome over it, both seen from inside.
RoomMesh buildRoom() {
    RoomMesh room;
    const auto side = [](std::uint32_t index) {
        const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(index) / ROOM_SIDES;
        return Vec3{std::sin(angle), 0.0f, std::cos(angle)};
    };
    constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
    room.m_vertices.push_back({{}, UP});
    for (std::uint32_t index = 0; index <= ROOM_SIDES; ++index) {
        room.m_vertices.push_back({side(index) * ROOM_RADIUS, UP});
    }
    for (std::uint32_t index = 0; index < ROOM_SIDES; ++index) {
        room.m_indices.insert(room.m_indices.end(), {0, index + 1, index + 2});
    }
    const auto dome = static_cast<std::uint32_t>(room.m_vertices.size());
    for (std::uint32_t ring = 0; ring <= ROOM_RINGS; ++ring) {
        const float rise = 0.5f * std::numbers::pi_v<float> * static_cast<float>(ring) / ROOM_RINGS;
        for (std::uint32_t index = 0; index <= ROOM_SIDES; ++index) {
            const Vec3 out = side(index) * std::cos(rise) + UP * std::sin(rise);
            room.m_vertices.push_back({out * ROOM_RADIUS, Vec3{-out.x, std::min(-out.y, 0.0f), -out.z}});
        }
    }
    constexpr std::uint32_t ROW = ROOM_SIDES + 1;
    for (std::uint32_t ring = 0; ring < ROOM_RINGS; ++ring) {
        for (std::uint32_t index = 0; index < ROOM_SIDES; ++index) {
            const std::uint32_t at = dome + ring * ROW + index;
            room.m_indices.insert(room.m_indices.end(), {at, at + ROW, at + 1, at + 1, at + ROW, at + ROW + 1});
        }
    }
    return room;
}

}  // namespace

struct Studio::State {
    State(Render::ForwardRenderer& renderer, Render::SceneGraph& scene) : m_renderer(renderer), m_scene(scene) {
    }

    ~State() {
        for (const Render::Entity entity : m_lamps) {
            m_scene.destroyEntity(entity);
        }
        m_scene.destroyEntity(m_room);
        m_mesh.reset();
        if (!m_look.isNull()) {
            m_renderer.removeMaterial(m_look);
        }
        m_renderer.clearEnvironment();
    }

    bool createRoom(const Render::MaterialShaderLibrary& library) {
        constexpr std::string_view FAMILY = "CreatorStudio";
        const Render::MaterialShaderVariant* variant = library.find(FAMILY, library.supportedFeatures(FAMILY));
        const std::shared_ptr<const Render::MaterialShader> shader =
            variant == nullptr ? nullptr : m_renderer.materialShader(*variant);
        if (shader == nullptr) {
            return false;
        }
        m_material = Render::Material::create(m_renderer.device(), shader, {.m_label = FAMILY});
        const std::optional<Render::MaterialHandle> look =
            m_material == nullptr
                ? std::nullopt
                : m_renderer.addMaterial(
                      m_material, {.m_doubleSided = true, .m_use = Render::SurfaceUse::CAMERA, .m_isBackdrop = true});
        if (!look.has_value()) {
            return false;
        }
        m_look = *look;
        const RoomMesh room = buildRoom();
        using Input = Render::MaterialVertexInput;
        const std::array parts{GpuMesh::Part{.m_material = m_look}};
        m_mesh = GpuMesh::create(
            m_renderer,
            "studio",
            {.m_stride = sizeof(RoomVertex),
             .m_attributes =
                 {{Input::POSITION, Junk::Rhi::VertexFormat::FLOAT32X3, 0},
                  {Input::NORMAL, Junk::Rhi::VertexFormat::FLOAT32X3, 12}}},
            std::as_bytes(std::span(room.m_vertices)),
            std::array{room.m_indices},
            parts);
        const std::optional<Render::Entity> entity = m_scene.createEntity({}, {});
        if (m_mesh == nullptr || !entity.has_value()) {
            return false;
        }
        m_room = *entity;
        return m_scene.setComponent(m_room, m_mesh->drawing());
    }

    bool createLamps() {
        for (std::size_t index = 0; index < LAMPS.size(); ++index) {
            const std::optional<Render::Entity> entity = m_scene.createEntity({}, {});
            if (!entity.has_value()) {
                return false;
            }
            m_lamps[index] = *entity;
            const Lamp& lamp = LAMPS[index];
            const Render::Light light{
                .type = Render::LightType::DIRECTIONAL,
                .color = lamp.m_colour,
                .intensity = lamp.m_intensity,
                .castsShadows = lamp.m_shadows};
            if (!m_scene.setComponent(*entity, light)) {
                return false;
            }
        }
        return true;
    }

    void set(std::string_view name, const Vec4& value) {
        static_cast<void>(m_material->setParameter(name, value));
    }

    Render::ForwardRenderer& m_renderer;
    Render::SceneGraph& m_scene;
    StudioSettings m_settings{};
    std::unique_ptr<StudioLight> m_light;
    std::shared_ptr<Render::Material> m_material;
    Render::MaterialHandle m_look{};
    std::unique_ptr<GpuMesh> m_mesh;
    Render::Entity m_room{};
    std::array<Render::Entity, LAMPS.size()> m_lamps{};
};

Studio::Studio(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

Studio::~Studio() = default;

std::unique_ptr<Studio> Studio::create(
    Render::ForwardRenderer& renderer,
    const Render::MaterialShaderLibrary& library,
    Render::SceneGraph& scene,
    const StudioSettings& settings) {
    auto state = std::make_unique<State>(renderer, scene);
    state->m_settings = settings;
    state->m_light = StudioLight::create(renderer.device());
    if (state->m_light == nullptr || !state->createLamps() || !state->createRoom(library)) {
        JUNK_LOG_ERROR(TAG, "createStudioFailed: reason=device");
        return nullptr;
    }
    state->set("lit", {0.235f, 0.238f, 0.250f, 7.0f});
    state->set("unlit", {0.030f, 0.032f, 0.037f, 0.0f});
    state->set("ground", {0.165f, 0.163f, 0.165f, 3.4f});
    std::unique_ptr<Studio> studio(new Studio(std::move(state)));
    studio->setFeet({Vec3{0.1f, 0.0f, 0.0f}, Vec3{-0.1f, 0.0f, 0.0f}});
    studio->turn(0.0f, 4.0f);
    return studio;
}

void Studio::turn(float yaw, float distance) {
    State& state = *m_state;
    for (std::size_t index = 0; index < LAMPS.size(); ++index) {
        const Quat turned = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, yaw * LAMPS[index].m_follows);
        const Vec3 shines = normalize(rotate(turned, LAMPS[index].m_from)) * -1.0f;
        state.m_scene.setLocalTransform(
            state.m_lamps[index], Transform{.rotation = turnBetween({0.0f, 0.0f, -1.0f}, shines)});
    }
    const Vec3 pool =
        normalize(Vec3{-std::sin(yaw) - 0.25f * std::cos(yaw), 0.10f, -std::cos(yaw) + 0.25f * std::sin(yaw)});
    state.set("pool", Vec4::fromVec3(pool, 0.0f));
    static_cast<void>(state.m_material->upload());
    static_cast<void>(state.m_renderer.setEnvironment(
        state.m_light->environment(), {.m_intensity = ENVIRONMENT_SHARE, .m_rotation = yaw}));
    static_cast<void>(state.m_renderer.setShadowSettings(
        {.m_cascadeCount = 1,
         .m_cascadeResolution = state.m_settings.m_shadowTexels,
         .m_distance = distance + std::clamp(distance * SHADOW_REACH_SHARE, LEAST_SHADOW_REACH, SHADOW_REACH),
         .m_casterDistance = 3.0f,
         .m_depthBias = 0.0018f,
         .m_normalBias = 1.2f}));
}

void Studio::setShadowTexels(std::uint32_t texels) {
    m_state->m_settings.m_shadowTexels = texels;
}

void Studio::setFeet(const std::array<Vec3, 2>& feet) {
    m_state->set("leftFoot", Vec4::fromVec3(feet[0], 0.0f));
    m_state->set("rightFoot", Vec4::fromVec3(feet[1], 0.0f));
    static_cast<void>(m_state->m_material->upload());
}

}  // namespace MakersDozen::Creator
