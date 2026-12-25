#include "MakersDozen/Tools/Physics/ClipTracking.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <utility>

#include "Junk/Animation/Pose.h"
#include "Junk/Assets/JunkFormat.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Character/RagdollDescription.h"
#include "MakersDozen/Ragdoll/ActiveRagdoll.h"

namespace MakersDozen::Tools::Physics {
namespace {

using Common::RigidTransform;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using MakersDozen::Ragdoll::ActiveRagdoll;

/// The runtime's side of the ragdoll, whose names the tools share.
namespace Runtime = MakersDozen::Character;

constexpr double STEP = 1.0 / 60.0;
constexpr double GRAVITY = 9.81;
/// How stiffly the motors spring towards the clip, in hertz: enough to hold the whole body up, so that what a joint
/// cannot follow is what its strength, its range or a touch keeps it from.
constexpr float MOTOR_FREQUENCY = 20.0f;
/// A motor that gives more than this share of its torque counts as at its limit.
constexpr float FULL_LOAD = 0.99f;
/// A point of the body this near the floor, in metres, is what the body stands or lies on.
constexpr double TOUCHING = 0.04;
/// A body whose centre of mass moves slower than this, in metres per second, stands still.
constexpr double STILL = 0.15;
/// The shortest time a body stands still for, in seconds.
constexpr double STILL_SECONDS = 0.3;
/// The pelvis tells which way the body faces while the cosine of its lean is above this.
constexpr double UPRIGHT = 0.7;
/// A foot points somewhere while this much of its length shows from above.
constexpr double FLAT_FOOT = 0.5;
/// What the names of the feet start with: they are left out of the floor check, because their boxes cannot bend at the
/// toes and dip into the floor with every step.
constexpr std::string_view FOOT = "foot";
constexpr double DEGREES = 180.0 / std::numbers::pi;
/// The directions `distanceOutside` looks in.
constexpr std::size_t DIRECTIONS = 180;

using Pair = std::pair<std::uint32_t, std::uint32_t>;

[[nodiscard]] Vec3 toVec3(const Vec3d& v) {
    return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

[[nodiscard]] Quat toQuat(const Common::Quatd& q) {
    return {static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z), static_cast<float>(q.w)};
}

[[nodiscard]] Junk::Core::Vec4 toVec4(const Common::Quatd& q) {
    return {static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z), static_cast<float>(q.w)};
}

[[nodiscard]] Transform toTransform(const RigidTransform& t) {
    return Transform{.translation = toVec3(t.translation), .rotation = toQuat(Common::toQuat(t.rotation))};
}

[[nodiscard]] std::string withDigits(double value, int digits) {
    const double scale = std::pow(10.0, digits);
    const std::string text = std::to_string(std::round(value * scale) / scale);
    return text.substr(0, text.find('.') + (digits > 0 ? 1 + static_cast<std::size_t>(digits) : 0));
}

[[nodiscard]] Runtime::RagdollDescription describe(const Ragdoll& ragdoll) {
    Runtime::RagdollDescription description;
    for (const RagdollBody& body : ragdoll.m_bodies) {
        Runtime::RagdollPart part;
        part.m_node = body.m_bone;
        part.m_parent = body.m_parent;
        part.m_body.m_name = body.m_name;
        part.m_body.m_shape = body.m_shape == BodyShape::BOX ? Runtime::BodyShape::BOX : Runtime::BodyShape::CAPSULE;
        part.m_body.m_center = toVec3(body.m_center);
        part.m_body.m_rotation = toVec4(body.m_rotation);
        part.m_body.m_radius = static_cast<float>(body.m_radius);
        part.m_body.m_halfHeight = static_cast<float>(body.m_halfHeight);
        part.m_body.m_halfExtents = toVec3(body.m_halfExtents);
        part.m_body.m_mass = static_cast<float>(body.m_mass);
        if (body.m_joint) {
            const RagdollJoint& joint = *body.m_joint;
            part.m_joint = Runtime::RagdollJointComponent{
                .m_kind =
                    joint.m_kind == JointKind::HINGE ? Runtime::JointKind::HINGE : Runtime::JointKind::SWING_TWIST,
                .m_axis = toVec3(joint.m_axis),
                .m_planeAxis = toVec3(joint.m_planeAxis),
                .m_minAngle = static_cast<float>(joint.m_minAngle),
                .m_maxAngle = static_cast<float>(joint.m_maxAngle),
                .m_swingCenter = toVec4(joint.m_swingCenter),
                .m_planeHalfCone = static_cast<float>(joint.m_planeHalfCone),
                .m_normalHalfCone = static_cast<float>(joint.m_normalHalfCone),
                .m_motorTorque = static_cast<float>(joint.m_motorTorque)};
        }
        description.m_parts.push_back(std::move(part));
    }
    return description;
}

/// The clip as poses of the engine, looked up at any time.
class Playback {
public:
    Playback(const Motion::FittedClip& clip, const Character::Skeleton& skeleton) :
            m_frameSeconds(clip.m_frameSeconds) {
        for (const std::int32_t parent : skeleton.m_parents) {
            m_rig.m_parents.push_back(parent < 0 ? Junk::Assets::NO_INDEX : static_cast<std::uint32_t>(parent));
        }
        for (std::size_t bone = 0; bone < skeleton.m_names.size(); ++bone) {
            const std::int32_t parent = skeleton.m_parents[bone];
            const RigidTransform& rest = skeleton.m_restPoses[bone];
            m_rest.push_back(toTransform(
                parent < 0
                    ? rest
                    : Common::compose(Common::inverse(skeleton.m_restPoses[static_cast<std::size_t>(parent)]), rest)));
        }
        for (std::size_t frame = 0; frame < Motion::frameCount(clip); ++frame) {
            Junk::Animation::Pose pose;
            for (std::size_t bone = 0; bone < clip.m_boneCount; ++bone) {
                pose.push_back(toTransform(clip.m_locals[frame * clip.m_boneCount + bone]));
            }
            m_frames.push_back(std::move(pose));
        }
    }

    [[nodiscard]] const Junk::Animation::Rig& rig() const {
        return m_rig;
    }
    [[nodiscard]] const Junk::Animation::Pose& rest() const {
        return m_rest;
    }
    [[nodiscard]] double seconds() const {
        return static_cast<double>(m_frames.size() - 1) * m_frameSeconds;
    }

    [[nodiscard]] Junk::Animation::Pose at(double seconds) const {
        const double place = std::clamp(seconds / m_frameSeconds, 0.0, static_cast<double>(m_frames.size() - 1));
        const std::size_t before = std::min(static_cast<std::size_t>(place), m_frames.size() - 2);
        Junk::Animation::Pose pose;
        for (std::size_t bone = 0; bone < m_rest.size(); ++bone) {
            pose.push_back(Junk::Animation::blendTransforms(
                m_frames[before][bone],
                m_frames[before + 1][bone],
                static_cast<float>(place - static_cast<double>(before))));
        }
        return pose;
    }

    [[nodiscard]] std::vector<Transform> worldAt(double seconds) const {
        std::vector<Transform> world;
        Junk::Animation::worldTransforms(m_rig, at(seconds), {}, world);
        return world;
    }

private:
    double m_frameSeconds;
    Junk::Animation::Rig m_rig;
    Junk::Animation::Pose m_rest;
    std::vector<Junk::Animation::Pose> m_frames;
};

/// The angle between two rotations, in radians.
[[nodiscard]] double angleBetween(const Quat& a, const Quat& b) {
    const Quat turn = Junk::Core::conjugate(a) * b;
    return 2.0 * std::atan2(std::sqrt(turn.x * turn.x + turn.y * turn.y + turn.z * turn.z), std::abs(turn.w));
}

/// The pairs of ragdoll parts that touch, kept up to date by the world's contact events.
class Touching {
public:
    void follow(const Junk::Physics::PhysicsWorld& world, const ActiveRagdoll& ragdoll) {
        for (const Junk::Physics::ContactEvent& event : world.contactEvents()) {
            const std::optional<std::uint32_t> a = ragdoll.partOf(event.m_bodyA);
            const std::optional<std::uint32_t> b = ragdoll.partOf(event.m_bodyB);
            if (!a || !b) {
                continue;
            }
            const Pair pair = std::minmax(*a, *b);
            if (event.m_type == Junk::Physics::ContactEventType::ADDED) {
                m_pairs.insert(pair);
            } else {
                m_pairs.erase(pair);
            }
        }
    }
    [[nodiscard]] const std::set<Pair>& pairs() const {
        return m_pairs;
    }

private:
    std::set<Pair> m_pairs;
};

/// Places the bodies of `ragdoll` in `world` as they are at the start of `clip`, moving as they do over its first step.
void start(ActiveRagdoll& ragdoll, const Playback& clip) {
    const std::vector<Transform> now = clip.worldAt(0.0);
    const std::vector<Transform> next = clip.worldAt(STEP);
    const float rate = static_cast<float>(1.0 / STEP);
    for (std::uint32_t part = 0; part < ragdoll.partCount(); ++part) {
        const Transform& from = now[ragdoll.node(part)];
        const Transform& to = next[ragdoll.node(part)];
        const Junk::Physics::BodyId body = ragdoll.body(part);
        ragdoll.physics().setTransform(body, from.translation, from.rotation);
        ragdoll.physics().setLinearVelocity(body, (to.translation - from.translation) * rate);
        Quat turn = to.rotation * Junk::Core::conjugate(from.rotation);
        if (turn.w < 0.0f) {
            turn = Quat{-turn.x, -turn.y, -turn.z, -turn.w};
        }
        ragdoll.physics().setAngularVelocity(body, Vec3{turn.x, turn.y, turn.z} * (2.0f * rate));
    }
}

/// A ragdoll in a world of its own, its root moved along the clip and every joint driven by its motor.
struct Stage {
    std::unique_ptr<Junk::Physics::PhysicsWorld> m_world;
    std::unique_ptr<ActiveRagdoll> m_ragdoll;
    Touching m_touching{};

    /// Drives the ragdoll to `pose` over one step.
    void step(const Junk::Animation::Pose& pose) {
        m_ragdoll->drive(pose, {}, static_cast<float>(STEP));
        static_cast<void>(m_world->step(static_cast<float>(STEP)));
        m_touching.follow(*m_world, *m_ragdoll);
    }
};

/// The ragdoll standing in the character's rest pose, or `std::nullopt` when it cannot be made.
[[nodiscard]] std::optional<Stage> setUp(const Runtime::RagdollDescription& description, const Playback& clip) {
    std::unique_ptr<Junk::Physics::PhysicsWorld> world = Junk::Physics::PhysicsWorld::create(
        {.m_maxBodies = 64, .m_maxBodyPairs = 1024, .m_maxContactConstraints = 1024});
    if (world == nullptr) {
        return std::nullopt;
    }
    std::unique_ptr<ActiveRagdoll> ragdoll = ActiveRagdoll::create(
        *world,
        description,
        clip.rig(),
        clip.rest(),
        {},
        {.m_mode = MakersDozen::Ragdoll::PartMode::POWERED, .m_motorFrequency = MOTOR_FREQUENCY});
    if (ragdoll == nullptr) {
        return std::nullopt;
    }
    ragdoll->setMode(0, MakersDozen::Ragdoll::PartMode::ANIMATED);
    return Stage{std::move(world), std::move(ragdoll)};
}

/// The angle `turn` turns about `axis`, a unit vector, when it is taken as a swing after a twist about that axis.
[[nodiscard]] double twistAbout(const Quat& turn, const Vec3d& axis) {
    return 2.0 * std::atan2(turn.x * axis.x + turn.y * axis.y + turn.z * axis.z, turn.w);
}

/// How far the joint of `part` is from the clip's when its bodies are where `ragdoll` has them and the clip's bones at
/// `target`. A hinge is compared by its bend alone: the clip's forearm and shin may twist, which their bodies cannot.
[[nodiscard]] double
jointError(const ActiveRagdoll& ragdoll, const Ragdoll& source, std::uint32_t part, std::span<const Transform> target) {
    const std::optional<std::uint32_t> parent = ragdoll.parent(part);
    if (!parent) {
        return 0.0;
    }
    const Quat wanted =
        Junk::Core::conjugate(target[ragdoll.node(*parent)].rotation) * target[ragdoll.node(part)].rotation;
    const Quat actual =
        Junk::Core::conjugate(ragdoll.partTransform(*parent).rotation) * ragdoll.partTransform(part).rotation;
    const RagdollJoint& joint = *source.m_bodies[part].m_joint;
    if (joint.m_kind == JointKind::HINGE) {
        return std::abs(twistAbout(Junk::Core::conjugate(actual) * wanted, joint.m_axis));
    }
    return angleBetween(wanted, actual);
}

/// Plays the clip through the ragdoll and fills in the parts and touches of `report`. False when the bodies cannot be
/// made.
[[nodiscard]] bool playThrough(const Playback& clip, const Ragdoll& source, TrackingReport& report) {
    const Runtime::RagdollDescription description = describe(source);
    std::optional<Stage> rest = setUp(description, clip);
    std::optional<Stage> stage = setUp(description, clip);
    if (!rest || !stage) {
        return false;
    }
    rest->step(clip.rest());
    start(*stage->m_ragdoll, clip);
    std::map<Pair, double> touchSeconds;
    const auto steps = static_cast<std::size_t>(std::floor(clip.seconds() / STEP + 1e-6));
    for (std::size_t step = 1; step <= steps; ++step) {
        const double seconds = static_cast<double>(step) * STEP;
        stage->step(clip.at(seconds));
        std::vector<Pair> pairs;
        std::ranges::set_difference(stage->m_touching.pairs(), rest->m_touching.pairs(), std::back_inserter(pairs));
        for (const Pair& pair : pairs) {
            touchSeconds[pair] += STEP;
        }
        const std::vector<Transform> target = clip.worldAt(seconds);
        for (std::uint32_t part = 0; part < stage->m_ragdoll->partCount(); ++part) {
            PartTracking& tracking = report.m_parts[part];
            if (const double angle = jointError(*stage->m_ragdoll, source, part, target); angle > tracking.m_angle) {
                tracking.m_angle = angle;
                tracking.m_seconds = seconds;
                tracking.m_touching.clear();
                for (const auto& [first, second] : pairs) {
                    if (first == part || second == part) {
                        tracking.m_touching.push_back(source.m_bodies[first == part ? second : first].m_name);
                    }
                }
            }
            if (stage->m_ragdoll->motorLoad(part, static_cast<float>(STEP)) >= FULL_LOAD) {
                tracking.m_motorSeconds += STEP;
            }
        }
    }
    for (const auto& [pair, seconds] : touchSeconds) {
        report.m_touches.push_back({source.m_bodies[pair.first].m_name, source.m_bodies[pair.second].m_name, seconds});
    }
    return true;
}

struct GroundPoint {
    double m_x = 0.0;
    double m_z = 0.0;
};

/// The body as a whole at one step of the clip.
struct Stance {
    Vec3d m_center{};
    /// Where the body touches the floor; empty while it is in the air.
    std::vector<GroundPoint> m_ground;
    /// How far each body of the ragdoll is under the floor.
    std::vector<double> m_sunk;
};

/// The points of `body`, in its bone's frame, that may touch the floor, and how far below them its surface is.
[[nodiscard]] std::pair<std::vector<Vec3d>, double> outline(const RagdollBody& body) {
    const Common::Mat3d turn = Common::toMat3(body.m_rotation);
    std::vector<Vec3d> points;
    if (body.m_shape == BodyShape::CAPSULE) {
        for (const double side : {-1.0, 1.0}) {
            points.push_back(body.m_center + turn * Vec3d{0.0, side * body.m_halfHeight, 0.0});
        }
        return {std::move(points), body.m_radius};
    }
    for (const double x : {-1.0, 1.0}) {
        for (const double y : {-1.0, 1.0}) {
            for (const double z : {-1.0, 1.0}) {
                points.push_back(
                    body.m_center +
                    turn * Vec3d{x * body.m_halfExtents.x, y * body.m_halfExtents.y, z * body.m_halfExtents.z});
            }
        }
    }
    return {std::move(points), 0.0};
}

[[nodiscard]] Stance stanceOf(const Ragdoll& ragdoll, std::span<const RigidTransform> world) {
    Stance stance;
    for (const RagdollBody& body : ragdoll.m_bodies) {
        const RigidTransform& bone = world[body.m_bone];
        stance.m_center =
            stance.m_center + Common::transformPoint(bone, body.m_center) * (body.m_mass / ragdoll.m_mass);
        const auto [points, below] = outline(body);
        double sunk = 0.0;
        for (const Vec3d& point : points) {
            const Vec3d place = Common::transformPoint(bone, point);
            if (place.y - below < TOUCHING) {
                stance.m_ground.push_back({place.x, place.z});
            }
            sunk = std::max(sunk, below - place.y);
        }
        stance.m_sunk.push_back(sunk);
    }
    return stance;
}

/// How far `point` is outside the smallest convex shape around `around`, which holds at least one point.
[[nodiscard]] double distanceOutside(const GroundPoint& point, std::span<const GroundPoint> around) {
    double furthest = 0.0;
    for (std::size_t index = 0; index < DIRECTIONS; ++index) {
        const double angle = 2.0 * std::numbers::pi * static_cast<double>(index) / static_cast<double>(DIRECTIONS);
        const double x = std::cos(angle);
        const double z = std::sin(angle);
        double reach = -std::numeric_limits<double>::infinity();
        for (const GroundPoint& other : around) {
            reach = std::max(reach, (other.m_x - point.m_x) * x + (other.m_z - point.m_z) * z);
        }
        furthest = std::max(furthest, -reach);
    }
    return furthest;
}

/// Finds the flight that lasts longest beyond what a body thrown from the same height would fly.
void measureFlight(std::span<const Stance> stances, double frameSeconds, TrackingReport& report, double& start) {
    std::size_t frame = 0;
    while (frame < stances.size()) {
        const std::size_t first = frame;
        while (frame < stances.size() && stances[frame].m_ground.empty()) {
            ++frame;
        }
        if (frame == first) {
            ++frame;
            continue;
        }
        const double takeOff = stances[first == 0 ? 0 : first - 1].m_center.y;
        const double landing = stances[std::min(frame, stances.size() - 1)].m_center.y;
        double top = std::max(takeOff, landing);
        for (std::size_t index = first; index < frame; ++index) {
            top = std::max(top, stances[index].m_center.y);
        }
        const double seconds = static_cast<double>(frame - first) * frameSeconds;
        const double thrown = std::sqrt(2.0 * (top - takeOff) / GRAVITY) + std::sqrt(2.0 * (top - landing) / GRAVITY);
        if (report.m_flightSeconds == 0.0 || seconds - thrown > report.m_flightSeconds - report.m_thrownSeconds) {
            report.m_flightSeconds = seconds;
            report.m_thrownSeconds = thrown;
            start = static_cast<double>(first) * frameSeconds;
        }
    }
}

/// How far the centre of mass is outside what the body stands on at each frame where it stands still, else 0.
[[nodiscard]] std::vector<double> leans(std::span<const Stance> stances, double frameSeconds) {
    std::vector<double> result(stances.size(), 0.0);
    std::size_t frame = 1;
    while (frame + 1 < stances.size()) {
        const std::size_t first = frame;
        while (frame + 1 < stances.size() && !stances[frame].m_ground.empty() &&
               Common::length(stances[frame + 1].m_center - stances[frame - 1].m_center) < 2.0 * frameSeconds * STILL) {
            ++frame;
        }
        if (static_cast<double>(frame - first) * frameSeconds >= STILL_SECONDS) {
            for (std::size_t index = first; index < frame; ++index) {
                const Vec3d& center = stances[index].m_center;
                result[index] = distanceOutside({center.x, center.z}, stances[index].m_ground);
            }
        }
        frame = std::max(frame, first + 1);
    }
    return result;
}

/// The angle, seen from above, between where the foot `bone` points and where the pelvis faces; 0 when either stands
/// too steeply to tell.
[[nodiscard]] double
footTurn(const Character::Skeleton& skeleton, std::span<const RigidTransform> world, std::size_t bone) {
    const auto turnedForward = [&](std::size_t index) {
        const Common::Mat3d turn = world[index].rotation * Common::transpose(skeleton.m_restPoses[index].rotation);
        return std::pair{turn * Vec3d{0.0, 0.0, 1.0}, turn * Vec3d{0.0, 1.0, 0.0}};
    };
    const auto [facing, up] = turnedForward(0);
    const Vec3d foot = turnedForward(bone).first;
    if (up.y < UPRIGHT || std::hypot(foot.x, foot.z) < FLAT_FOOT) {
        return 0.0;
    }
    return std::abs(std::atan2(facing.z * foot.x - facing.x * foot.z, facing.x * foot.x + facing.z * foot.z));
}

[[nodiscard]] std::string degrees(double radians) {
    return withDigits(radians * DEGREES, 0) + " degrees";
}

[[nodiscard]] std::string centimetres(double metres) {
    return withDigits(metres * 100.0, 0) + " cm";
}

constexpr std::array<std::string_view, 3> LEG = {"thigh.", "shin.", "foot."};

/// Whether the parts called `first` and `second` belong to different legs.
[[nodiscard]] bool areOppositeLegs(std::string_view first, std::string_view second) {
    const auto isLeg = [](std::string_view name) {
        return std::ranges::any_of(LEG, [&](std::string_view part) { return name.starts_with(part); });
    };
    return isLeg(first) && isLeg(second) && first.back() != second.back();
}

/// The end of a sentence about a part that touches `parts`; empty when it touches none.
[[nodiscard]] std::string against(const std::vector<std::string>& parts) {
    std::string text;
    for (const std::string& part : parts) {
        text += (text.empty() ? ", against " : " and ") + part;
    }
    return text;
}

[[nodiscard]] std::string at(double seconds) {
    return " at " + withDigits(seconds, 2) + " s";
}

}  // namespace

ToolResult<TrackingReport> checkTracking(
    const Motion::FittedClip& clip,
    const Character::Skeleton& skeleton,
    const Ragdoll& ragdoll,
    const TrackingLimits& limits) {
    const std::size_t frames = Motion::frameCount(clip);
    if (frames < 2 || clip.m_boneCount != skeleton.m_names.size() || !(clip.m_frameSeconds > 0.0)) {
        return Common::toolFailure<TrackingReport>(
            ToolErrorCode::INVALID_ARGUMENT, "the clip needs two frames or more of the character's skeleton");
    }
    TrackingReport report;
    for (const RagdollBody& body : ragdoll.m_bodies) {
        report.m_parts.push_back(PartTracking{.m_name = body.m_name});
    }
    const Playback playback(clip, skeleton);
    if (!playThrough(playback, ragdoll, report)) {
        return Common::toolFailure<TrackingReport>(
            ToolErrorCode::INVALID_DATA, "the character's ragdoll cannot be made");
    }
    for (const PartTracking& part : report.m_parts) {
        const bool isCrossed = std::ranges::any_of(
            part.m_touching, [&](const std::string& other) { return areOppositeLegs(part.m_name, other); });
        if (part.m_angle > (isCrossed ? limits.m_crossedLegs : limits.m_angle)) {
            report.m_flags.push_back(
                part.m_name + " gets " + degrees(part.m_angle) + " away from its pose" + at(part.m_seconds) +
                against(part.m_touching));
        }
        if (part.m_motorSeconds > limits.m_motorShare * playback.seconds()) {
            std::vector<std::string> pressed;
            for (const PartTouch& touch : report.m_touches) {
                if (touch.m_seconds > 0.5 * part.m_motorSeconds &&
                    (touch.m_first == part.m_name || touch.m_second == part.m_name)) {
                    pressed.push_back(touch.m_first == part.m_name ? touch.m_second : touch.m_first);
                }
            }
            report.m_flags.push_back(
                part.m_name + " needs all the strength of its joint for " + withDigits(part.m_motorSeconds, 2) +
                " of " + withDigits(playback.seconds(), 2) + " s" + against(pressed));
        }
    }

    std::vector<Stance> stances;
    std::array<std::pair<double, std::size_t>, 2> turns{};
    constexpr std::array<std::string_view, 2> FEET = {"foot.L", "foot.R"};
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const std::vector<RigidTransform> world = Motion::fittedWorldPose(clip, skeleton, frame);
        stances.push_back(stanceOf(ragdoll, world));
        for (std::size_t side = 0; side < FEET.size() && !clip.m_contacts.empty(); ++side) {
            const auto bone =
                static_cast<std::size_t>(std::ranges::find(skeleton.m_names, FEET[side]) - skeleton.m_names.begin());
            if (bone < skeleton.m_names.size() &&
                (clip.m_contacts[frame][2 * side] || clip.m_contacts[frame][2 * side + 1])) {
                turns[side] = std::max(turns[side], std::pair{footTurn(skeleton, world, bone), frame});
            }
        }
    }
    for (std::size_t side = 0; side < FEET.size(); ++side) {
        report.m_footTurn = std::max(report.m_footTurn, turns[side].first);
        if (turns[side].first > limits.m_footTurn) {
            report.m_flags.push_back(
                std::string(FEET[side]) + " stands turned " + degrees(turns[side].first) + " from the pelvis" +
                at(static_cast<double>(turns[side].second) * clip.m_frameSeconds));
        }
    }
    for (std::size_t part = 0; part < report.m_parts.size(); ++part) {
        if (ragdoll.m_bodies[part].m_name.starts_with(FOOT)) {
            continue;
        }
        const auto deepest = std::ranges::max_element(stances, {}, [&](const Stance& s) { return s.m_sunk[part]; });
        report.m_parts[part].m_sunk = deepest->m_sunk[part];
        if (deepest->m_sunk[part] > limits.m_sunk) {
            report.m_flags.push_back(
                report.m_parts[part].m_name + " is " + centimetres(deepest->m_sunk[part]) + " under the floor" +
                at(static_cast<double>(deepest - stances.begin()) * clip.m_frameSeconds));
        }
    }
    double flightStart = 0.0;
    measureFlight(stances, clip.m_frameSeconds, report, flightStart);
    if (report.m_flightSeconds - report.m_thrownSeconds > limits.m_flight) {
        report.m_flags.push_back(
            "the body is off the ground for " + withDigits(report.m_flightSeconds, 2) + " s" + at(flightStart) + ", " +
            withDigits(report.m_thrownSeconds, 2) + " s being what its rise and fall take");
    }
    const std::vector<double> lean = leans(stances, clip.m_frameSeconds);
    const auto worst = std::ranges::max_element(lean);
    report.m_balance = *worst;
    if (report.m_balance > limits.m_balance) {
        report.m_flags.push_back(
            "the body stands still with its weight " + centimetres(report.m_balance) + " outside its feet" +
            at(static_cast<double>(worst - lean.begin()) * clip.m_frameSeconds));
    }
    return ToolResult<TrackingReport>::success(std::move(report));
}

nlohmann::json trackingJson(const TrackingReport& report) {
    nlohmann::json parts = nlohmann::json::array();
    for (const PartTracking& part : report.m_parts) {
        parts.push_back(
            {{"name", part.m_name},
             {"angle", part.m_angle},
             {"seconds", part.m_seconds},
             {"touching", part.m_touching},
             {"motorSeconds", part.m_motorSeconds},
             {"sunk", part.m_sunk}});
    }
    nlohmann::json touches = nlohmann::json::array();
    for (const PartTouch& touch : report.m_touches) {
        touches.push_back(
            {{"parts", nlohmann::json::array({touch.m_first, touch.m_second})}, {"seconds", touch.m_seconds}});
    }
    return {
        {"parts", std::move(parts)},
        {"touches", std::move(touches)},
        {"flightSeconds", report.m_flightSeconds},
        {"thrownSeconds", report.m_thrownSeconds},
        {"footTurn", report.m_footTurn},
        {"balance", report.m_balance},
        {"flags", report.m_flags}};
}

}  // namespace MakersDozen::Tools::Physics
