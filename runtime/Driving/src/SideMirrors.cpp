#include "SideMirrors.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

#include "Junk/Core/Aabb.h"
#include "Junk/Core/Quat.h"

namespace MakersDozen::Driving {

namespace Physics = Junk::Physics;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Physics::BodyId;
using Vehicles::Part;

namespace {

/// Tells the sensors of mirrors from those of games.
constexpr std::uint64_t MIRROR_MARK = 0x4D69'7272'6F72'2121;
/// What a mirror weighs, in kilograms.
constexpr float MASS = 1.2f;
/// How much of its speed towards what it hits a mirror has afterwards, away from it, and how much of the speed along
/// it is lost.
constexpr float BOUNCE = 0.3f;
constexpr float SCRAPE = 0.35f;
/// The fastest that the other vehicle goes when two mirrors meet, in metres a second.
constexpr float FASTEST = 70.0f;
constexpr float THINNEST = 0.02f;

Vec3 placed(const Transform& space, const Vec3& point) {
    return space.translation + rotate(space.rotation, point);
}

/// Half the measures of the box along the axes of the space that `turn` leads to, around one with half the measures
/// `half`.
Vec3 turnedExtents(const Quat& turn, const Vec3& half) {
    const Vec3 x = rotate(turn, Vec3{half.x, 0.0f, 0.0f});
    const Vec3 y = rotate(turn, Vec3{0.0f, half.y, 0.0f});
    const Vec3 z = rotate(turn, Vec3{0.0f, 0.0f, half.z});
    return {
        std::abs(x.x) + std::abs(y.x) + std::abs(z.x),
        std::abs(x.y) + std::abs(y.y) + std::abs(z.y),
        std::abs(x.z) + std::abs(y.z) + std::abs(z.z)};
}

/// Where a point that goes from `from` to `to` enters the box with half the measures `half` around the origin.
struct Entry {
    float m_share = 0.0f;
    /// The side of the box, pointing outwards.
    Vec3 m_normal{};
};

std::optional<Entry> entryOf(const Vec3& from, const Vec3& to, const Vec3& half) {
    float first = 0.0f;
    float last = 1.0f;
    float shallowest = std::numeric_limits<float>::max();
    Vec3 crossed{};
    Vec3 nearest{};
    for (const auto axis : {&Vec3::x, &Vec3::y, &Vec3::z}) {
        const float way = to.*axis - from.*axis;
        const float side = from.*axis < 0.0f ? -1.0f : 1.0f;
        const float outside = std::abs(from.*axis) - half.*axis;
        if (outside > 0.0f && -side * way < outside) {
            return std::nullopt;
        }
        if (outside > 0.0f && outside / std::abs(way) >= first) {
            first = outside / std::abs(way);
            crossed = {};
            crossed.*axis = side;
        }
        if (way != 0.0f) {
            const float beyond = way > 0.0f ? half.*axis - from.*axis : half.*axis + from.*axis;
            last = std::min(last, beyond / std::abs(way));
        }
        if (-outside < shallowest) {
            shallowest = -outside;
            nearest = {};
            nearest.*axis = side;
        }
    }
    if (first > last) {
        return std::nullopt;
    }
    return Entry{first, first > 0.0f ? crossed : nearest};
}

}  // namespace

SideMirrors::SideMirrors(Physics::PhysicsWorld& world, BodyId chassis, const DrivingSettings& settings) :
        m_world(world), m_chassis(chassis), m_layer(settings.m_layer), m_sensorLayer(settings.m_looseLayer) {
}

SideMirrors::~SideMirrors() {
    for (Mirror& mirror : m_mirrors) {
        dropSensor(mirror);
    }
}

std::unique_ptr<SideMirrors> SideMirrors::create(
    Physics::PhysicsWorld& world,
    const Vehicles::Vehicle& vehicle,
    BodyId chassis,
    const DrivingSettings& settings) {
    std::unique_ptr<SideMirrors> mirrors(new SideMirrors(world, chassis, settings));
    const Transform place = world.transform(chassis).value_or(Transform{});
    for (std::size_t index = 0; index < mirrors->m_mirrors.size(); ++index) {
        Mirror& mirror = mirrors->m_mirrors[index];
        mirror.m_part = index == 0 ? Part::MIRROR_LEFT : Part::MIRROR_RIGHT;
        mirror.m_isThere = vehicle.rig()[mirror.m_part].m_isThere;
        if (!mirror.m_isThere) {
            continue;
        }
        const Junk::Core::Aabb& bounds = vehicle.boundsOf(mirror.m_part);
        mirror.m_middle = center(bounds);
        mirror.m_half = componentMax(halfExtents(bounds), Vec3{THINNEST, THINNEST, THINNEST});
        const std::optional<Physics::Shape> shape = Physics::Shape::box(mirror.m_half);
        if (!shape.has_value()) {
            return nullptr;
        }
        mirror.m_shape = *shape;
        if (!vehicle.isOff(mirror.m_part) && !mirrors->addSensor(mirror, place)) {
            return nullptr;
        }
    }
    return mirrors;
}

bool SideMirrors::addSensor(Mirror& mirror, const Transform& place) {
    const std::optional<BodyId> sensor = m_world.createBody(
        {.m_shape = mirror.m_shape,
         .m_motion = Physics::MotionType::KINEMATIC,
         .m_position = placed(place, mirror.m_middle),
         .m_rotation = place.rotation,
         .m_layer = m_sensorLayer,
         .m_sensor = true,
         .m_userData = MIRROR_MARK});
    mirror.m_sensor = sensor.value_or(BodyId{});
    mirror.m_isOn = sensor.has_value();
    mirror.m_velocity = {};
    return mirror.m_isOn;
}

void SideMirrors::dropSensor(Mirror& mirror) {
    if (mirror.m_sensor.isSet()) {
        m_world.destroyBody(mirror.m_sensor);
        mirror.m_sensor = {};
    }
    mirror.m_isOn = false;
}

std::optional<SideMirrors::Obstruction>
SideMirrors::solidAhead(const Mirror& mirror, const Transform& before, const Transform& now) const {
    Physics::LayerMask layers = 0;
    for (std::uint8_t layer = 0; layer < Physics::LAYER_COUNT; ++layer) {
        layers |= m_world.layersCollide(m_layer, layer) ? Physics::LayerMask{1} << layer : 0U;
    }
    const Vec3 from = placed(before, mirror.m_middle);
    const std::vector<Physics::ShapeHit> hits = m_world.castShape(
        mirror.m_shape,
        from,
        now.rotation,
        placed(now, mirror.m_middle) - from,
        {.m_layers = layers, .m_ignore = m_chassis});
    if (hits.empty()) {
        return std::nullopt;
    }
    const Physics::ShapeHit& hit = hits.front();
    const Vec3 arm = hit.m_point - m_world.position(hit.m_body).value_or(hit.m_point);
    const float mass = m_world.mass(hit.m_body).value_or(0.0f);
    return Obstruction{
        .m_body = hit.m_body,
        .m_share = hit.m_fraction,
        .m_point = hit.m_point,
        .m_normal = hit.m_normal,
        .m_velocity = m_world.linearVelocity(hit.m_body).value_or(Vec3{}) +
                      cross(m_world.angularVelocity(hit.m_body).value_or(Vec3{}), arm),
        .m_weight = mass > 0.0f ? mass / (mass + MASS) : 1.0f};
}

std::optional<SideMirrors::Obstruction>
SideMirrors::mirrorAhead(const Mirror& mirror, const Transform& before, const Transform& now, float seconds) const {
    const Vec3 from = placed(before, mirror.m_middle);
    const Vec3 to = placed(now, mirror.m_middle);
    const std::optional<Physics::Shape> around =
        Physics::Shape::sphere(length(mirror.m_half) + length(to - from) + FASTEST * seconds);
    const Physics::QueryFilter sensors{
        .m_layers = Physics::LayerMask{1} << m_sensorLayer, .m_ignore = mirror.m_sensor, .m_sensors = true};
    std::optional<Obstruction> found;
    if (!around.has_value()) {
        return found;
    }
    for (const BodyId other : m_world.overlap(*around, to, {}, sensors)) {
        const std::optional<Transform> place = m_world.transform(other);
        const std::optional<Physics::Shape> shape = m_world.shape(other);
        const bool isOwn = std::ranges::find(m_mirrors, other, &Mirror::m_sensor) != m_mirrors.end();
        if (isOwn || !place.has_value() || !shape.has_value() || m_world.userData(other) != MIRROR_MARK) {
            continue;
        }
        const Vec3 velocity = m_world.linearVelocity(other).value_or(Vec3{});
        const Quat back = conjugate(now.rotation);
        const Vec3 half = mirror.m_half + turnedExtents(back * place->rotation, halfExtents(shape->localBounds()));
        const std::optional<Entry> entry = entryOf(
            rotate(back, from - (place->translation - velocity * seconds)),
            rotate(back, to - place->translation),
            half);
        if (entry.has_value() && (!found.has_value() || entry->m_share < found->m_share)) {
            const Vec3 mine = lerp(from, to, entry->m_share);
            const Vec3 theirs = place->translation - velocity * (seconds * (1.0f - entry->m_share));
            found = Obstruction{
                .m_body = other,
                .m_share = entry->m_share,
                .m_point = (mine + theirs) * 0.5f,
                .m_normal = rotate(now.rotation, entry->m_normal),
                .m_velocity = velocity,
                .m_weight = 0.5f};
        }
    }
    return found;
}

std::vector<MirrorKnock> SideMirrors::advance(const Transform& before, const Transform& now, float seconds) {
    std::vector<MirrorKnock> knocks;
    for (Mirror& mirror : m_mirrors) {
        if (!mirror.m_isOn) {
            dropSensor(mirror);
            continue;
        }
        const Vec3 velocity = (placed(now, mirror.m_middle) - placed(before, mirror.m_middle)) * (1.0f / seconds);
        const std::optional<Obstruction> solid = solidAhead(mirror, before, now);
        const std::optional<Obstruction> other = mirrorAhead(mirror, before, now, seconds);
        if (velocity != mirror.m_velocity || velocity != Vec3{}) {
            mirror.m_velocity = velocity;
            m_world.setTransform(mirror.m_sensor, placed(now, mirror.m_middle), now.rotation);
            m_world.setLinearVelocity(mirror.m_sensor, velocity);
        }
        if (!solid.has_value() && !other.has_value()) {
            continue;
        }
        const Obstruction& hit =
            !other.has_value() || (solid.has_value() && solid->m_share <= other->m_share) ? *solid : *other;
        const Vec3 against = velocity - hit.m_velocity;
        const float closing = std::max(-dot(against, hit.m_normal), 0.0f);
        const Vec3 along = against + hit.m_normal * closing;
        const Vec3 change = (hit.m_normal * (closing * (1.0f + BOUNCE)) - along * SCRAPE) * hit.m_weight;
        std::ignore = m_world.addImpulseAt(hit.m_body, change * -MASS, hit.m_point);
        mirror.m_isOn = false;
        knocks.push_back({.m_part = mirror.m_part, .m_share = hit.m_share, .m_point = hit.m_point, .m_change = change});
    }
    return knocks;
}

void SideMirrors::remove(Part part) {
    const auto mirror = std::ranges::find(m_mirrors, part, &Mirror::m_part);
    if (mirror != m_mirrors.end()) {
        mirror->m_isOn = false;
    }
}

bool SideMirrors::restore(const Transform& place) {
    bool isWhole = true;
    for (Mirror& mirror : m_mirrors) {
        dropSensor(mirror);
        isWhole = (!mirror.m_isThere || addSensor(mirror, place)) && isWhole;
    }
    return isWhole;
}

}  // namespace MakersDozen::Driving
