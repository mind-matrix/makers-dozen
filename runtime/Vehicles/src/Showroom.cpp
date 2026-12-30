#include "MakersDozen/Vehicles/Showroom.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec4.h"
#include "Junk/Render/Light.h"
#include "Junk/Render/Material.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/MeshRenderer.h"
#include "Junk/Render/Shadows.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Shaders/VehicleShowroomVariants.h"
#include "MakersDozen/Lighting/BakedLight.h"
#include "Surroundings.h"

namespace MakersDozen::Vehicles {

namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;
using Junk::Core::Quat;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

namespace {

constexpr std::string_view TAG = "Vehicles";
constexpr std::string_view FAMILY = "VehicleShowroom";
constexpr float RADIUS = 400.0f;
/// How far the floor reaches from what is on it, and how high above it things still cast shadows, against its size.
constexpr float FLOOR_REACH = 1.9f;
constexpr float CASTS_FROM = 1.2f;
constexpr float LEAST_CASTS_FROM = 8.0f;
/// How far things are held off their own shadows, in metres, at least and against their size.
constexpr float LEAST_HELD_OFF = 0.006f;
constexpr float HELD_OFF = 0.0025f;
/// How far below the water close by that far away is drawn, in metres, so that no wave lets it through.
constexpr float BELOW_WAVES = 2.5f;
/// The parts of the mesh by their bits.
constexpr std::uint32_t DOME_PART = 2;
/// The colour of deep water far away, and its roughness.
constexpr Vec4 DEEP_WATER{0.014f, 0.055f, 0.062f, 0.16f};
/// How high the hills around a lake and an airfield are at most, as sines.
constexpr float LAKE_HILLS = 0.105f;
constexpr float AIRFIELD_HILLS = 0.055f;
constexpr std::uint32_t SIDES = 64;
constexpr std::uint32_t RINGS = 24;
/// The bit of `Render::MeshRenderer::hiddenParts` that hides the floor.
constexpr std::uint64_t FLOOR_PART = 1;
constexpr std::size_t SETTING_COUNT = static_cast<std::size_t>(Setting::COUNT);

/// A light far away, and where it comes from.
struct Lamp {
    Vec3 m_from{0.0f, 1.0f, 0.0f};
    Vec3 m_colour{1.0f, 1.0f, 1.0f};
    float m_intensity = 0.0f;
};

/// What makes a `Setting`, apart from the light around it.
struct Place {
    /// The first casts shadows.
    std::array<Lamp, 2> m_lamps{};
    float m_environment = 1.0f;
    Vec3 m_floor{};
    float m_floorRoughness = 0.5f;
    /// How much the floor varies from place to place.
    float m_grain = 0.0f;
    /// How wet the floor is.
    float m_wetness = 0.0f;
    /// The distance at which the floor has become part of what is around.
    float m_reach = 30.0f;
};

constexpr std::array<Place, SETTING_COUNT> PLACES{{
    {.m_lamps =
         {{{.m_from = {0.60f, 1.35f, 0.55f}, .m_colour = {1.0f, 0.97f, 0.93f}, .m_intensity = 1.5f},
           {.m_from = {-0.85f, 0.70f, -0.70f}, .m_colour = {0.88f, 0.94f, 1.0f}, .m_intensity = 0.9f}}},
     .m_floor = {0.055f, 0.056f, 0.060f},
     .m_floorRoughness = 0.20f,
     .m_grain = 0.10f,
     .m_reach = 15.0f},
    {.m_lamps = {{{.m_from = {0.80f, 0.95f, 0.42f}, .m_colour = {1.0f, 0.94f, 0.84f}, .m_intensity = 6.6f}, {}}},
     .m_environment = 0.80f,
     .m_floor = {0.100f, 0.098f, 0.095f},
     .m_floorRoughness = 0.85f,
     .m_grain = 0.55f,
     .m_reach = 90.0f},
    {.m_lamps =
         {{{.m_from = {0.42f, 1.10f, 0.70f}, .m_colour = {1.0f, 0.70f, 0.38f}, .m_intensity = 1.5f},
           {.m_from = {-1.0f, 0.55f, -0.30f}, .m_colour = {0.55f, 0.62f, 1.0f}, .m_intensity = 0.35f}}},
     .m_environment = 1.5f,
     .m_floor = {0.040f, 0.040f, 0.042f},
     .m_floorRoughness = 0.55f,
     .m_grain = 0.55f,
     .m_wetness = 0.8f,
     .m_reach = 60.0f},
}};

/// Whether `ground` has the fields around the airfield, up to a far horizon.
bool isInCountry(Ground ground) {
    return ground == Ground::AIRFIELD || ground == Ground::LAKE;
}

/// The place that `setting` is with `ground`.
Place placeOf(Setting setting, Ground ground) {
    Place place = PLACES[static_cast<std::size_t>(setting)];
    if (isInCountry(ground) && setting == Setting::NIGHT) {
        place.m_lamps = {
            {{.m_from = {0.42f, 1.10f, 0.70f}, .m_colour = {0.66f, 0.78f, 1.0f}, .m_intensity = 0.85f},
             {.m_from = {-1.0f, 0.55f, -0.30f}, .m_colour = {1.0f, 0.78f, 0.55f}, .m_intensity = 0.35f}}};
        place.m_wetness = 0.0f;
    }
    return place;
}

struct GroundVertex {
    Vec3 m_position{};
    /// 1 on the floor and 0 on the dome over it.
    Vec3 m_normal{};
};

/// A floor with a dome over it, seen from inside.
struct Scenery {
    std::vector<GroundVertex> m_vertices;
    /// First those of the floor.
    std::vector<std::uint32_t> m_indices;
    std::size_t m_floorIndices = 0;
};

Scenery buildScenery() {
    Scenery ground;
    const auto addRow = [&](const auto& pointAt, const Vec3& normal) {
        const auto first = static_cast<std::uint32_t>(ground.m_vertices.size());
        for (std::uint32_t side = 0; side <= SIDES; ++side) {
            const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(side) / SIDES;
            ground.m_vertices.push_back({pointAt(Vec3{std::sin(angle), 0.0f, std::cos(angle)}), normal});
        }
        return first;
    };
    const auto addBand = [&](std::uint32_t inner, std::uint32_t outer) {
        for (std::uint32_t side = 0; side < SIDES; ++side) {
            ground.m_indices.insert(
                ground.m_indices.end(),
                {inner + side, outer + side, outer + side + 1, inner + side, outer + side + 1, inner + side + 1});
        }
    };
    const auto ringAt = [](std::uint32_t ring) {
        const float share = static_cast<float>(ring) / RINGS;
        return RADIUS * share * share * share;
    };
    for (std::uint32_t ring = 0; ring <= RINGS; ++ring) {
        const std::uint32_t row = addRow([&](const Vec3& out) { return out * ringAt(ring); }, {0.0f, 1.0f, 0.0f});
        if (ring > 0) {
            addBand(row - SIDES - 1, row);
        }
    }
    ground.m_floorIndices = ground.m_indices.size();
    for (std::uint32_t ring = 0; ring <= RINGS; ++ring) {
        const float rise = 0.5f * std::numbers::pi_v<float> * static_cast<float>(ring) / RINGS;
        const std::uint32_t row = addRow(
            [&](const Vec3& out) { return (out * std::cos(rise) + Vec3{0.0f, std::sin(rise), 0.0f}) * RADIUS; },
            {0.0f, 0.0f, 0.0f});
        if (ring > 0) {
            addBand(row - SIDES - 1, row);
        }
    }
    return ground;
}

/// The turn that brings the way lights shine, -z, to `shines`, a unit vector that does not point up or down.
Quat turnTowards(const Vec3& shines) {
    constexpr Vec3 AHEAD{0.0f, 0.0f, -1.0f};
    return Quat::fromAxisAngle(normalize(cross(AHEAD, shines)), std::acos(dot(AHEAD, shines)));
}

}  // namespace

struct Showroom::State {
    State(Render::ForwardRenderer& renderer, Render::SceneGraph& scene) : m_renderer(renderer), m_scene(scene) {
    }

    ~State() {
        for (const Render::Entity entity : m_lamps) {
            m_scene.destroyEntity(entity);
        }
        m_scene.destroyEntity(m_scenery);
        m_scene.destroyEntity(m_land);
        if (!m_mesh.isNull()) {
            m_renderer.removeMesh(m_mesh);
        }
        if (!m_look.isNull()) {
            m_renderer.removeMaterial(m_look);
        }
        m_renderer.clearEnvironment();
        for (const Rhi::BufferHandle buffer : {m_vertices, m_indices}) {
            if (!buffer.isNull()) {
                m_renderer.device().release(buffer);
            }
        }
    }

    State(const State&) = delete;
    State& operator=(const State&) = delete;

    [[nodiscard]] bool createLook() {
        const std::unique_ptr<Render::MaterialShaderLibrary> library =
            Render::MaterialShaderLibrary::create(Junk::Shaders::VehicleShowroomVariants::sources());
        const Render::MaterialShaderVariant* const variant =
            library == nullptr ? nullptr : library->find(FAMILY, library->supportedFeatures(FAMILY));
        const std::shared_ptr<const Render::MaterialShader> shader =
            variant == nullptr ? nullptr : m_renderer.materialShader(*variant);
        m_material =
            shader == nullptr ? nullptr : Render::Material::create(m_renderer.device(), shader, {.m_label = FAMILY});
        const std::optional<Render::MaterialHandle> look =
            m_material == nullptr
                ? std::nullopt
                : m_renderer.addMaterial(
                      m_material, {.m_doubleSided = true, .m_use = Render::SurfaceUse::CAMERA, .m_isBackdrop = true});
        m_look = look.value_or(Render::MaterialHandle{});
        return look.has_value();
    }

    [[nodiscard]] Rhi::BufferHandle upload(std::span<const std::byte> bytes, Rhi::BufferUsage usage) {
        const auto buffer = m_renderer.device().createBuffer(
            {.m_label = FAMILY, .m_size = bytes.size(), .m_usage = usage | Rhi::BufferUsage::COPY_DST});
        return buffer && m_renderer.device().writeBuffer(buffer.value(), 0, bytes) ? buffer.value()
                                                                                   : Rhi::BufferHandle{};
    }

    [[nodiscard]] bool createGround() {
        const Scenery ground = buildScenery();
        m_vertices = upload(std::as_bytes(std::span(ground.m_vertices)), Rhi::BufferUsage::VERTEX);
        m_indices = upload(std::as_bytes(std::span(ground.m_indices)), Rhi::BufferUsage::INDEX);
        if (m_vertices.isNull() || m_indices.isNull()) {
            return false;
        }
        using Input = Render::MaterialVertexInput;
        Render::MeshPrimitive floor{
            .m_vertexBuffer = m_vertices,
            .m_vertexCount = static_cast<std::uint32_t>(ground.m_vertices.size()),
            .m_layout =
                {.m_stride = sizeof(GroundVertex),
                 .m_attributes =
                     {{Input::POSITION, Rhi::VertexFormat::FLOAT32X3, offsetof(GroundVertex, m_position)},
                      {Input::NORMAL, Rhi::VertexFormat::FLOAT32X3, offsetof(GroundVertex, m_normal)}}},
            .m_indexBuffer = m_indices,
            .m_indexFormat = Rhi::IndexFormat::UINT32,
            .m_indexCount = static_cast<std::uint32_t>(ground.m_floorIndices),
            .m_bounds = {.min = {-RADIUS, 0.0f, -RADIUS}, .max = {RADIUS, RADIUS, RADIUS}},
            .m_material = m_look};
        Render::MeshPrimitive dome = floor;
        dome.m_indexOffset = ground.m_floorIndices * sizeof(std::uint32_t);
        dome.m_indexCount = static_cast<std::uint32_t>(ground.m_indices.size() - ground.m_floorIndices);
        const std::array primitives{floor, dome};
        const std::optional<Render::MeshHandle> mesh = m_renderer.addMesh(primitives);
        const std::optional<Render::Entity> scenery = m_scene.createEntity();
        const std::optional<Render::Entity> land = m_scene.createEntity();
        m_mesh = mesh.value_or(Render::MeshHandle{});
        m_scenery = scenery.value_or(Render::Entity{});
        m_land = land.value_or(Render::Entity{});
        return mesh.has_value() && scenery.has_value() && land.has_value();
    }

    [[nodiscard]] bool createLamps() {
        for (Render::Entity& lamp : m_lamps) {
            const std::optional<Render::Entity> entity = m_scene.createEntity();
            if (!entity.has_value()) {
                return false;
            }
            lamp = *entity;
        }
        return true;
    }

    [[nodiscard]] bool show(Setting setting, Ground wanted) {
        const Ground ground = setting == Setting::STUDIO && wanted == Ground::AIRFIELD ? Ground::FLOOR : wanted;
        std::unique_ptr<Lighting::BakedLight> light =
            Lighting::BakedLight::create(m_renderer.device(), FAMILY, [=](const Vec3& direction) {
                return surroundingLight(setting, ground, direction);
            });
        const Place place = placeOf(setting, ground);
        if (light == nullptr ||
            !m_renderer.setEnvironment(light->environment(), {.m_intensity = place.m_environment})) {
            return false;
        }
        m_light = std::move(light);
        m_setting = setting;
        m_wanted = wanted;
        m_ground = ground;
        for (std::size_t index = 0; index < m_lamps.size(); ++index) {
            const Lamp& lamp = place.m_lamps[index];
            m_scene.setLocalTransform(m_lamps[index], {.rotation = turnTowards(normalize(lamp.m_from) * -1.0f)});
            m_scene.setComponent(
                m_lamps[index],
                Render::Light{
                    .type = Render::LightType::DIRECTIONAL,
                    .color = lamp.m_colour,
                    .intensity = lamp.m_intensity,
                    .castsShadows = index == 0 && m_settings.m_shadowTexels > 0});
        }
        return applySettings();
    }

    [[nodiscard]] bool applySettings() {
        const Place place = placeOf(m_setting, m_ground);
        const bool isCountry = isInCountry(m_ground);
        const bool isLake = m_ground == Ground::LAKE;
        const bool isWater = m_ground == Ground::WATER;
        const float reach = isCountry ? COUNTRY_REACH : std::max(place.m_reach, FLOOR_REACH * m_settings.m_size);
        const bool hasHills = m_setting == Setting::DAY && m_ground != Ground::FLOOR;
        const Vec4 floor = isLake ? DEEP_WATER : Vec4::fromVec3(place.m_floor, place.m_floorRoughness);
        const Vec4 nature{place.m_grain, place.m_wetness, reach, static_cast<float>(m_setting)};
        m_scale = isCountry ? COUNTRY_REACH / RADIUS : 1.0f;
        const Vec4 shore{
            hasHills ? place.m_environment : 0.0f,
            isWater ? LAKE_HILLS : AIRFIELD_HILLS,
            static_cast<float>(m_ground),
            m_scale};
        m_scene.setComponent(
            m_scenery, Render::MeshRenderer{.mesh = m_mesh, .material = {}, .hiddenParts = isWater ? FLOOR_PART : 0U});
        m_scene.setComponent(
            m_land,
            Render::MeshRenderer{
                .mesh = m_mesh, .material = {}, .hiddenParts = isLake ? DOME_PART : DOME_PART | FLOOR_PART});
        centre();
        return m_material->setParameter("floor", floor) && m_material->setParameter("nature", nature) &&
               m_material->setParameter("shore", shore) && m_material->upload() &&
               m_renderer.setShadowSettings(
                   {.m_cascadeCount = m_settings.m_shadowTexels > 0 ? 1U : 0U,
                    .m_cascadeResolution = std::max(m_settings.m_shadowTexels, 1U),
                    .m_distance = m_settings.m_shadowDistance,
                    .m_casterDistance = std::max(LEAST_CASTS_FROM, CASTS_FROM * m_settings.m_size),
                    .m_depthBias = std::max(LEAST_HELD_OFF, HELD_OFF * m_settings.m_size),
                    .m_normalBias = 1.4f});
    }

    /// Puts what is around the middle there.
    void centre() {
        const Vec3 scale{m_scale, m_scale, m_scale};
        const float height = m_ground == Ground::LAKE ? -BELOW_WAVES : 0.0f;
        m_scene.setLocalTransform(m_scenery, {.translation = {m_middle.x, height, m_middle.z}, .scale = scale});
        m_scene.setLocalTransform(m_land, {.translation = {m_middle.x, SHORE_HEIGHT, m_middle.z}, .scale = scale});
    }

    Render::ForwardRenderer& m_renderer;
    Render::SceneGraph& m_scene;
    ShowroomSettings m_settings{};
    Setting m_setting = Setting::STUDIO;
    Ground m_ground = Ground::FLOOR;
    /// The one that was asked for.
    Ground m_wanted = Ground::FLOOR;
    /// How much larger than its mesh the place is, and its middle.
    float m_scale = 1.0f;
    Vec3 m_middle{};
    std::unique_ptr<Lighting::BakedLight> m_light;
    std::shared_ptr<Render::Material> m_material;
    Render::MaterialHandle m_look{};
    Rhi::BufferHandle m_vertices{};
    Rhi::BufferHandle m_indices{};
    Render::MeshHandle m_mesh{};
    Render::Entity m_scenery{};
    /// The land around a lake.
    Render::Entity m_land{};
    std::array<Render::Entity, 2> m_lamps{};
};

/// The shader of the showroom draws the shore with the same waves.
float shoreAt(float turn) {
    return 2150.0f + 430.0f * std::sin(2.0f * turn + 0.6f) + 270.0f * std::sin(3.0f * turn + 2.1f) +
           115.0f * std::sin(5.0f * turn + 4.0f) + 46.0f * std::sin(11.0f * turn) +
           17.0f * std::sin(23.0f * turn + 1.0f);
}

Showroom::Showroom(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

Showroom::~Showroom() = default;

std::unique_ptr<Showroom> Showroom::create(
    Render::ForwardRenderer& renderer,
    Render::SceneGraph& scene,
    Setting setting,
    const ShowroomSettings& settings) {
    auto state = std::make_unique<State>(renderer, scene);
    state->m_settings = settings;
    if (!state->createLook() || !state->createGround() || !state->createLamps() ||
        !state->show(setting, Ground::FLOOR)) {
        JUNK_LOG_ERROR(TAG, "createShowroomFailed: reason=device");
        return nullptr;
    }
    return std::unique_ptr<Showroom>(new Showroom(std::move(state)));
}

bool Showroom::show(Setting setting, Ground ground) {
    return m_state->show(setting, ground);
}

void Showroom::setSettings(const ShowroomSettings& settings) {
    m_state->m_settings = settings;
    if (!m_state->applySettings()) {
        JUNK_LOG_ERROR(TAG, "setShowroomFailed: reason=device");
    }
}

void Showroom::follow(const Vec3& middle) {
    m_state->m_middle = middle;
    m_state->centre();
}

Setting Showroom::setting() const noexcept {
    return m_state->m_setting;
}

Ground Showroom::ground() const noexcept {
    return m_state->m_wanted;
}

}  // namespace MakersDozen::Vehicles
