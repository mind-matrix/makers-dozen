#include "MakersDozen/Driving/Course.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Afloat.h"
#include "Between.h"
#include "Junk/Core/Aabb.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec4.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/Shape.h"
#include "Junk/Render/Material.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/MeshRenderer.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Shaders/ObstacleVariants.h"
#include "MakersDozen/Water/BodyMotion.h"
#include "MakersDozen/Water/FloatingHull.h"
#include "ObstacleShape.h"

namespace MakersDozen::Driving {

namespace Physics = Junk::Physics;
namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;
using Junk::Core::Aabb;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

namespace {

constexpr std::string_view TAG = "Driving";
constexpr std::string_view FAMILY = "Obstacle";
constexpr std::size_t KINDS = static_cast<std::size_t>(ObstacleKind::COUNT);
constexpr float ROAD_REACH = 10000.0f;
/// How far from the origin the land around a lake reaches, how deep into the water, and how wide its slope there is.
constexpr float LAND_REACH = 14000.0f;
constexpr float LAND_DEPTH = 1.5f;
constexpr float LAND_THICKNESS = 20.0f;
constexpr float SLOPE_WIDTH = 9.0f;
constexpr float ROAD_FRICTION = 1.0f;
constexpr float OBSTACLE_FRICTION = 0.6f;
/// How soon the water stops what drifts in it, in one over seconds.
constexpr float WATER_DAMPING = 0.9f;
/// How high the weight of something that floats is, against its height, so that it stays upright.
constexpr float BALLAST_HEIGHT = 0.22f;
/// How hard its chain pulls a buoy back for each metre from where it is moored, in newtons, how much harder it does the
/// farther that is, and at most.
constexpr float MOORING = 70.0f;
constexpr float TAUT = 90.0f;
constexpr float MOST_MOORING = 8000.0f;

/// A corner as the shader reads it.
struct GpuCorner {
    Vec3 m_position{};
    Vec3 m_normal{};
    /// The colour, and the roughness.
    Vec4 m_surface{};
};

Render::MeshVertexLayout layoutOf() {
    using Input = Render::MaterialVertexInput;
    using Format = Rhi::VertexFormat;
    return {
        .m_stride = sizeof(GpuCorner),
        .m_attributes = {
            {Input::POSITION, Format::FLOAT32X3, offsetof(GpuCorner, m_position)},
            {Input::NORMAL, Format::FLOAT32X3, offsetof(GpuCorner, m_normal)},
            {Input::COLOR0, Format::FLOAT32X4, offsetof(GpuCorner, m_surface)}}};
}

}  // namespace

struct Course::State {
    /// An obstacle that stands on the road.
    struct Standing {
        Render::Entity m_entity{};
        Physics::BodyId m_body{};
        bool m_moves = false;
        Transform m_before{};
        Transform m_now{};
        /// Set for one that floats.
        std::optional<Water::FloatingHull> m_float{};
        /// Where a buoy is moored.
        std::optional<Vec3> m_mooring{};
    };

    State(Render::ForwardRenderer& renderer, Render::SceneGraph& scene, Physics::PhysicsWorld& world) :
            m_renderer(renderer), m_scene(scene), m_world(world) {
    }

    ~State() {
        clear();
        clearLand();
        for (const Render::MeshHandle mesh : m_meshes) {
            m_renderer.removeMesh(mesh);
        }
        if (!m_look.isNull()) {
            m_renderer.removeMaterial(m_look);
        }
        for (const Rhi::BufferHandle buffer : m_buffers) {
            m_renderer.device().release(buffer);
        }
        m_world.destroyBody(m_road);
    }

    State(const State&) = delete;
    State& operator=(const State&) = delete;

    void clear() {
        for (const Standing& standing : m_standing) {
            m_scene.destroyEntity(standing.m_entity);
            m_world.destroyBody(standing.m_body);
        }
        m_standing.clear();
    }

    void clearLand() {
        for (const Physics::BodyId land : m_land) {
            m_world.destroyBody(land);
        }
        m_land.clear();
    }

    /// Has land from the edge between each two corners of `shore` outwards.
    [[nodiscard]] bool layLand(std::span<const Vec3> shore) {
        clearLand();
        for (std::size_t index = 0; index < shore.size(); ++index) {
            std::vector<Vec3> corners;
            for (const Vec3& corner : {shore[index], shore[(index + 1) % shore.size()]}) {
                const Vec3 out = normalize(Vec3{corner.x, 0.0f, corner.z});
                const Vec3 far = out * LAND_REACH;
                corners.push_back(corner);
                corners.push_back(Vec3{corner.x, -LAND_DEPTH, corner.z} - out * SLOPE_WIDTH);
                corners.push_back({far.x, corner.y, far.z});
                corners.push_back({far.x, -LAND_THICKNESS, far.z});
                corners.push_back(Vec3{corner.x, -LAND_THICKNESS, corner.z} - out * SLOPE_WIDTH);
            }
            const std::optional<Physics::Shape> shape = Physics::Shape::convexHull(corners);
            const std::optional<Physics::BodyId> land =
                shape.has_value()
                    ? m_world.createBody(
                          {.m_shape = *shape, .m_motion = Physics::MotionType::STATIC, .m_friction = OBSTACLE_FRICTION})
                    : std::nullopt;
            if (!land.has_value()) {
                return false;
            }
            m_land.push_back(*land);
        }
        return true;
    }

    /// Has a road where there is no lake.
    [[nodiscard]] bool lay(const Water::Lake* lake) {
        m_lake = lake;
        if (lake != nullptr) {
            m_world.destroyBody(m_road);
            m_road = {};
            return true;
        }
        return m_road.isSet() || layRoad();
    }

    [[nodiscard]] bool layRoad() {
        const std::optional<Physics::Shape> slab = Physics::Shape::box({ROAD_REACH, 1.0f, ROAD_REACH});
        const std::optional<Physics::BodyId> road = slab.has_value() ? m_world.createBody(
                                                                           {.m_shape = *slab,
                                                                            .m_motion = Physics::MotionType::STATIC,
                                                                            .m_position = {0.0f, -1.0f, 0.0f},
                                                                            .m_friction = ROAD_FRICTION})
                                                                     : std::nullopt;
        m_road = road.value_or(Physics::BodyId{});
        return road.has_value();
    }

    [[nodiscard]] bool createKinds() {
        if (!createLook()) {
            return false;
        }
        for (std::size_t kind = 0; kind < KINDS; ++kind) {
            const std::optional<Physics::Shape> shape = collisionOf(static_cast<ObstacleKind>(kind));
            if (!shape.has_value() || !createMesh(static_cast<ObstacleKind>(kind))) {
                return false;
            }
            m_shapes[kind] = *shape;
        }
        return true;
    }

    [[nodiscard]] bool createLook() {
        const std::unique_ptr<Render::MaterialShaderLibrary> library =
            Render::MaterialShaderLibrary::create(Junk::Shaders::ObstacleVariants::sources());
        const Render::MaterialShaderVariant* const variant =
            library == nullptr ? nullptr : library->find(FAMILY, library->supportedFeatures(FAMILY));
        const std::shared_ptr<const Render::MaterialShader> shader =
            variant == nullptr ? nullptr : m_renderer.materialShader(*variant);
        std::shared_ptr<Render::Material> material =
            shader == nullptr ? nullptr : Render::Material::create(m_renderer.device(), shader, {.m_label = FAMILY});
        const std::optional<Render::MaterialHandle> look =
            material == nullptr ? std::nullopt : m_renderer.addMaterial(std::move(material), {});
        m_look = look.value_or(Render::MaterialHandle{});
        return look.has_value();
    }

    [[nodiscard]] bool createMesh(ObstacleKind kind) {
        std::vector<GpuCorner> corners;
        Aabb bounds{};
        for (const ObstaclePiece& piece : piecesOf(kind)) {
            const Vec4 surface = Vec4::fromVec3(piece.m_colour, piece.m_roughness);
            for (const ObstacleCorner& corner : piece.m_corners) {
                corners.push_back({.m_position = corner.m_position, .m_normal = corner.m_normal, .m_surface = surface});
                bounds = merge(bounds, Aabb{.min = corner.m_position, .max = corner.m_position});
            }
        }
        const std::span<const std::byte> bytes = std::as_bytes(std::span(corners));
        const auto buffer = m_renderer.device().createBuffer(
            {.m_label = FAMILY,
             .m_size = bytes.size(),
             .m_usage = Rhi::BufferUsageFlags{Rhi::BufferUsage::VERTEX, Rhi::BufferUsage::COPY_DST}});
        if (!buffer) {
            return false;
        }
        m_buffers.push_back(buffer.value());
        if (!m_renderer.device().writeBuffer(buffer.value(), 0, bytes)) {
            return false;
        }
        const std::array primitives{Render::MeshPrimitive{
            .m_vertexBuffer = buffer.value(),
            .m_vertexCount = static_cast<std::uint32_t>(corners.size()),
            .m_layout = layoutOf(),
            .m_bounds = bounds,
            .m_material = m_look}};
        const std::optional<Render::MeshHandle> mesh = m_renderer.addMesh(primitives);
        if (mesh.has_value()) {
            m_meshes.push_back(*mesh);
        }
        return mesh.has_value();
    }

    [[nodiscard]] bool putUp(const Obstacle& obstacle) {
        const auto kind = static_cast<std::size_t>(obstacle.m_kind);
        if (kind >= KINDS) {
            return false;
        }
        const float weight = weightOf(obstacle.m_kind);
        const bool floats = m_lake != nullptr && weight > 0.0f;
        const Physics::Shape& shape = m_shapes[kind];
        const Aabb bounds = shape.localBounds();
        const float ballast = bounds.min.y + BALLAST_HEIGHT * (bounds.max.y - bounds.min.y) - shape.centerOfMass().y;
        const std::optional<Physics::Shape> weighted =
            floats ? Physics::Shape::ballasted(shape, {0.0f, ballast, 0.0f}) : shape;
        if (!weighted.has_value()) {
            return false;
        }
        const Transform place{
            .translation = obstacle.m_position,
            .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, obstacle.m_heading)};
        const std::optional<Render::Entity> entity = m_scene.createEntity(place);
        const std::optional<Physics::BodyId> body = m_world.createBody(
            {.m_shape = *weighted,
             .m_motion = weight > 0.0f ? Physics::MotionType::DYNAMIC : Physics::MotionType::STATIC,
             .m_position = place.translation,
             .m_rotation = place.rotation,
             .m_mass = weight,
             .m_friction = obstacle.m_kind == ObstacleKind::RAMP ? ROAD_FRICTION : OBSTACLE_FRICTION,
             .m_linearDamping = floats ? WATER_DAMPING : Physics::BodyDesc{}.m_linearDamping,
             .m_angularDamping = floats ? WATER_DAMPING : Physics::BodyDesc{}.m_angularDamping,
             .m_allowSleeping = !floats});
        m_standing.push_back(
            {.m_entity = entity.value_or(Render::Entity{}),
             .m_body = body.value_or(Physics::BodyId{}),
             .m_moves = weight > 0.0f,
             .m_before = place,
             .m_now = place});
        if (floats) {
            m_standing.back().m_float = boxAfloat(bounds, weight, draughtOf(obstacle.m_kind));
            if (obstacle.m_kind == ObstacleKind::BUOY) {
                m_standing.back().m_mooring = place.translation;
            }
        }
        return entity.has_value() && body.has_value() &&
               m_scene.setComponent(*entity, Render::MeshRenderer{.mesh = m_meshes[kind], .material = {}});
    }

    /// Has the lake carry what floats on it during the next step of the world.
    void keepAfloat() {
        for (const Standing& standing : m_standing) {
            if (m_lake == nullptr || !standing.m_float.has_value()) {
                continue;
            }
            std::ignore = standing.m_float->push(m_world, standing.m_body, *m_lake);
            if (standing.m_mooring.has_value()) {
                const Water::BodyMotion motion = Water::BodyMotion::of(m_world, standing.m_body);
                const Vec3 away = *standing.m_mooring - motion.m_place.translation;
                const Vec3 level{away.x, 0.0f, away.z};
                const Vec3 pull = level * (MOORING + TAUT * dot(level, level));
                m_world.addForce(standing.m_body, pull * std::min(MOST_MOORING / std::max(length(pull), 1.0f), 1.0f));
            }
        }
    }

    Render::ForwardRenderer& m_renderer;
    Render::SceneGraph& m_scene;
    Physics::PhysicsWorld& m_world;
    Physics::BodyId m_road{};
    /// The land around a lake.
    std::vector<Physics::BodyId> m_land;
    const Water::Lake* m_lake = nullptr;
    std::vector<Rhi::BufferHandle> m_buffers;
    Render::MaterialHandle m_look{};
    /// By `ObstacleKind`.
    std::vector<Render::MeshHandle> m_meshes;
    std::array<Physics::Shape, KINDS> m_shapes{};
    std::vector<Standing> m_standing;
};

Course::Course(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

Course::~Course() = default;

std::unique_ptr<Course>
Course::create(Render::ForwardRenderer& renderer, Render::SceneGraph& scene, Physics::PhysicsWorld& world) {
    auto state = std::make_unique<State>(renderer, scene, world);
    if (!state->layRoad() || !state->createKinds()) {
        JUNK_LOG_ERROR(TAG, "createCourseFailed: reason=", state->m_road.isSet() ? "device" : "world");
        return nullptr;
    }
    return std::unique_ptr<Course>(new Course(std::move(state)));
}

bool Course::setUp(std::span<const Obstacle> obstacles, const Water::Lake* lake, std::span<const Vec3> shore) {
    m_state->clear();
    bool isWhole = m_state->lay(lake);
    isWhole = m_state->layLand(shore) && isWhole;
    for (const Obstacle& obstacle : obstacles) {
        isWhole = m_state->putUp(obstacle) && isWhole;
    }
    m_state->keepAfloat();
    if (!isWhole) {
        JUNK_LOG_ERROR(TAG, "setUpCourseFailed: reason=full, obstacles=", obstacles.size());
    }
    return isWhole;
}

void Course::advance() {
    for (State::Standing& standing : m_state->m_standing) {
        if (standing.m_moves) {
            standing.m_before = standing.m_now;
            standing.m_now = m_state->m_world.transform(standing.m_body).value_or(standing.m_now);
        }
    }
    m_state->keepAfloat();
}

void Course::draw(float share) {
    for (const State::Standing& standing : m_state->m_standing) {
        if (standing.m_moves) {
            m_state->m_scene.setLocalTransform(standing.m_entity, between(standing.m_before, standing.m_now, share));
        }
    }
}

}  // namespace MakersDozen::Driving
