#include "Stage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "Junk/Assets/PackRecords.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Pbr/Pbr.h"
#include "Junk/Physics/Shape.h"
#include "Junk/Render/Camera.h"
#include "Junk/Render/Light.h"
#include "Junk/Render/Material.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/MeshRenderer.h"
#include "Junk/Render/Shadows.h"
#include "Junk/Render/StandardMaterial.h"

namespace MakersDozen::CharacterGame {
namespace {

namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "CharacterGame";
constexpr Vec3 EYE{0.0f, 1.55f, 5.2f};
constexpr float FIELD_OF_VIEW = 0.62f;
constexpr float LOOKS_DOWN = 0.10f;
constexpr Vec3 SUNSHINE{-0.55f, -0.62f, -0.56f};

struct Corner {
    Vec3 m_position{};
    Vec3 m_normal{};
};

/// The corners of the triangles of a box around the origin that measures 1 along each side.
std::array<Corner, 36> boxCorners() {
    std::array<Corner, 36> corners{};
    std::size_t at = 0;
    for (const float side : {-1.0f, 1.0f}) {
        for (int axis = 0; axis < 3; ++axis) {
            const auto along = [&](float out, float right, float up) {
                const std::array<float, 3> values{out, right, up};
                const auto of = [&](int which) { return values[static_cast<std::size_t>((which - axis + 3) % 3)]; };
                return Vec3{of(0), of(1), of(2)};
            };
            constexpr std::array<std::array<float, 2>, 6> SQUARE{
                {{-0.5f, -0.5f}, {0.5f, -0.5f}, {0.5f, 0.5f}, {-0.5f, -0.5f}, {0.5f, 0.5f}, {-0.5f, 0.5f}}};
            for (const std::array<float, 2>& point : SQUARE) {
                corners[at++] = {
                    .m_position = along(side * 0.5f, point[0] * side, point[1]), .m_normal = along(side, 0.0f, 0.0f)};
            }
        }
    }
    return corners;
}

struct Box {
    Vec3 m_middle{};
    Vec3 m_size{};
    Vec3 m_colour{};
};

constexpr std::array<Box, 2> BOXES{{
    {.m_middle = {0.0f, -0.05f, 0.0f}, .m_size = {40.0f, 0.1f, 40.0f}, .m_colour = {0.30f, 0.29f, 0.26f}},
    {.m_middle = {-1.9f, 0.5f, -1.2f}, .m_size = {0.25f, 1.0f, 0.25f}, .m_colour = {0.42f, 0.27f, 0.15f}},
}};

}  // namespace

Stage::Stage(Rhi::RenderDeviceInterface& device, Render::ForwardRenderer& renderer, Render::SceneGraph& scene) :
        m_device(device), m_renderer(renderer), m_scene(scene) {
}

Stage::~Stage() {
    m_renderer.clearEnvironment();
    if (!m_corners.isNull()) {
        m_device.release(m_corners);
    }
}

std::unique_ptr<Stage>
Stage::create(Rhi::RenderDeviceInterface& device, Render::ForwardRenderer& renderer, Render::SceneGraph& scene) {
    std::unique_ptr<Stage> stage(new Stage(device, renderer, scene));
    if (!stage->createLight() || !stage->createBoxes() || !stage->createCamera()) {
        JUNK_LOG_ERROR(TAG, "createStageFailed: reason=device");
        return nullptr;
    }
    return stage;
}

bool Stage::createLight() {
    m_sky = Creator::StudioLight::create(m_device);
    const Vec3 ahead{0.0f, 0.0f, -1.0f};
    const Vec3 shines = normalize(SUNSHINE);
    const std::optional<Render::Entity> sun = m_scene.createEntity(
        {.rotation = Quat::fromAxisAngle(normalize(cross(ahead, shines)), std::acos(dot(ahead, shines)))});
    return m_sky != nullptr && sun.has_value() &&
           m_scene.setComponent(
               *sun,
               Render::Light{
                   .type = Render::LightType::DIRECTIONAL,
                   .color = {1.0f, 0.95f, 0.88f},
                   .intensity = 3.4f,
                   .castsShadows = true}) &&
           m_renderer.setEnvironment(m_sky->environment(), {.m_intensity = 0.7f}) &&
           m_renderer.setShadowSettings(
               {.m_cascadeCount = Render::MAX_SHADOW_CASCADES,
                .m_cascadeResolution = 2048,
                .m_distance = 14.0f,
                .m_cascadeSplit = 0.45f,
                .m_casterDistance = 10.0f,
                .m_depthBias = 0.004f});
}

bool Stage::createBoxes() {
    const std::array<Corner, 36> corners = boxCorners();
    const std::span<const std::byte> bytes = std::as_bytes(std::span(corners));
    const auto buffer = m_device.createBuffer(
        {.m_label = "stage",
         .m_size = bytes.size(),
         .m_usage = Rhi::BufferUsageFlags{Rhi::BufferUsage::VERTEX, Rhi::BufferUsage::COPY_DST}});
    if (!buffer || !m_device.writeBuffer(buffer.value(), 0, bytes)) {
        return false;
    }
    m_corners = buffer.value();
    const std::unique_ptr<Render::MaterialShaderLibrary> library =
        Render::MaterialShaderLibrary::create(Junk::Pbr::shaderSources());
    const Render::MaterialShaderVariant* variant = library == nullptr ? nullptr : library->find(Junk::Pbr::FAMILY, 0);
    const std::shared_ptr<const Render::MaterialShader> shader =
        variant == nullptr ? nullptr : m_renderer.materialShader(*variant);
    if (shader == nullptr) {
        return false;
    }
    std::vector<Render::MaterialTexture> textures;
    std::vector<Render::MaterialSampler> samplers;
    m_renderer.materialDefaults().fill(*shader, textures, samplers);
    for (const Box& box : BOXES) {
        std::shared_ptr<Render::Material> material = Render::Material::create(
            m_device, shader, {.m_label = "stage", .m_textures = textures, .m_samplers = samplers});
        if (material == nullptr || !Render::setStandardParameters(
                                       material->editParameters(),
                                       Junk::Assets::MaterialRecord{
                                           .m_baseColorFactor = {box.m_colour.x, box.m_colour.y, box.m_colour.z, 1.0f},
                                           .m_metallicFactor = 0.0f,
                                           .m_roughnessFactor = 0.9f})) {
            return false;
        }
        const std::optional<Render::MaterialHandle> look = m_renderer.addMaterial(std::move(material), {});
        const std::optional<Render::Entity> entity =
            m_scene.createEntity({.translation = box.m_middle, .scale = box.m_size});
        if (!look.has_value() || !entity.has_value()) {
            return false;
        }
        const Render::MeshPrimitive primitive{
            .m_vertexBuffer = m_corners,
            .m_vertexCount = static_cast<std::uint32_t>(corners.size()),
            .m_layout =
                {.m_stride = sizeof(Corner),
                 .m_attributes =
                     {{Render::MaterialVertexInput::POSITION, Rhi::VertexFormat::FLOAT32X3, 0},
                      {Render::MaterialVertexInput::NORMAL, Rhi::VertexFormat::FLOAT32X3, 12}}},
            .m_bounds = {.min = {-0.5f, -0.5f, -0.5f}, .max = {0.5f, 0.5f, 0.5f}},
            .m_material = *look};
        const std::optional<Render::MeshHandle> mesh = m_renderer.addMesh(std::span(&primitive, 1));
        if (!mesh.has_value() || !m_scene.setComponent(*entity, Render::MeshRenderer{.mesh = *mesh, .material = {}})) {
            return false;
        }
    }
    return true;
}

bool Stage::build(Junk::Physics::PhysicsWorld& world) {
    return std::ranges::all_of(BOXES, [&](const Box& box) {
        const std::optional<Junk::Physics::Shape> shape = Junk::Physics::Shape::box(box.m_size * 0.5f);
        return shape.has_value() &&
               world
                   .createBody(
                       {.m_shape = *shape, .m_motion = Junk::Physics::MotionType::STATIC, .m_position = box.m_middle})
                   .has_value();
    });
}

bool Stage::createCamera() {
    const std::optional<Render::Entity> camera =
        m_scene.createEntity({.translation = EYE, .rotation = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -LOOKS_DOWN)});
    m_camera = camera.value_or(Render::Entity{});
    return camera.has_value() &&
           m_scene.setComponent(
               m_camera, Render::Camera{.verticalFovRadians = FIELD_OF_VIEW, .nearZ = 0.1f, .farZ = 100.0f});
}

Render::Entity Stage::camera() const noexcept {
    return m_camera;
}

Vec3 Stage::viewer() noexcept {
    return EYE;
}

float Stage::heading() noexcept {
    return std::numbers::pi_v<float>;
}

float Stage::pixelsPerMetre(float height) noexcept {
    return height * 0.5f / std::tan(FIELD_OF_VIEW * 0.5f);
}

}  // namespace MakersDozen::CharacterGame
