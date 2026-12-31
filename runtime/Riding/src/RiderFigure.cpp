#include "MakersDozen/Riding/RiderFigure.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>

#include "Junk/Core/Log.h"
#include "Turning.h"

namespace MakersDozen::Riding {

namespace {

using Creator::AttachPoint;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "RiderFigure";

constexpr std::array<std::string_view, 2> SIDES{".L", ".R"};
constexpr std::array<AttachPoint, 2> PALMS{AttachPoint::LEFT_PALM, AttachPoint::RIGHT_PALM};
/// The joints of the back above the pelvis and of the neck with the head, and how much of a bend each takes.
constexpr std::array<std::string_view, 4> BACK{"spine04", "spine03", "spine02", "spine01"};
constexpr std::array<float, 4> BACK_SHARES{0.25f, 0.30f, 0.27f, 0.18f};
constexpr std::array<std::string_view, 4> NECK{"neck01", "neck02", "neck03", "head"};
constexpr std::array<float, 4> NECK_SHARES{0.25f, 0.33f, 0.5f, 1.0f};
/// How far the head turns against the chest, in radians.
constexpr float HEAD_FURTHEST = 1.15f;

/// How far a clavicle follows an arm that reaches, in radians, and from and to which share of the arm's length.
constexpr float CLAVICLE_FURTHEST = 0.24f;
constexpr float CLAVICLE_FROM = 0.75f;
constexpr float CLAVICLE_TO = 1.05f;
/// How straight limbs get, as a share of their length.
constexpr float STRAIGHTEST = 0.995f;
/// How far the toes point down from a foot at right angles to the shin while the foot hangs, in radians.
constexpr float FOOT_HANGS = 0.45f;

/// How deep the bottom of an average body is behind the hip joints, how high these are over a seat then, and how much
/// of what a body is deeper it sits higher.
constexpr float USUAL_DEPTH = 0.135f;
constexpr float USUAL_SITTING = 0.09f;
constexpr float DEPTH_COUNTS = 0.6f;
/// How far down a thigh its front is measured, and how far around there, as shares of its length.
constexpr float THIGH_DOWN = 0.66f;
constexpr float THIGH_AROUND = 0.08f;

/// The box around a palm in which the distance to a bar is known, and how fine.
constexpr float AROUND_PALM = 0.12f;
constexpr int AROUND_STEPS = 25;

Quat bent(const Vec3& bend, float share) {
    return normalize(
        turnAbout(Y_AXIS, bend.y * share) * turnAbout(X_AXIS, bend.x * share) * turnAbout(Z_AXIS, -bend.z * share));
}

/// Where the middle of a limb that hangs from `frame` points while the limb goes along `way`, when it points to `bends`
/// while the limb hangs, turned by `out` around it.
Vec3 bendsTo(const Quat& frame, const Vec3& way, const Vec3& bends, float out) {
    const Quat swung = turnBetween(Y_AXIS * -1.0f, rotate(conjugate(frame), way));
    return rotate(frame * swung * turnAbout(Y_AXIS, out), bends);
}

}  // namespace

RiderFigure::RiderFigure(const Creator::BodySpace& space, const Creator::MotionLibrary& library) :
        m_space(space), m_library(library) {
}

std::unique_ptr<RiderFigure> RiderFigure::create(
    const Creator::BodySpace& space,
    const Creator::MotionLibrary& library,
    const Creator::ArrayFile& holds) {
    std::unique_ptr<RiderFigure> figure(new RiderFigure(space, library));
    figure->m_points = Creator::AttachPoints::create(holds, space);
    figure->m_grasps = Creator::HandGrasps::create(holds, space);
    if (figure->m_points == nullptr || figure->m_grasps == nullptr) {
        return nullptr;
    }
    bool isComplete = true;
    const auto find = [&](std::string_view name) {
        const std::optional<std::size_t> joint = space.findJoint(name);
        isComplete = isComplete && joint.has_value();
        return joint.value_or(0);
    };
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const auto sided = [&](std::string_view name) { return find(std::string(name) + std::string(SIDES[side])); };
        figure->m_legs[side] = {sided("upperleg01"), sided("lowerleg01"), sided("foot")};
        figure->m_arms[side] = {sided("upperarm01"), sided("lowerarm01"), sided("wrist")};
        figure->m_clavicles[side] = sided("clavicle");
        figure->m_toes[side] = sided("toe2-1");
    }
    std::ranges::transform(BACK, figure->m_back.begin(), find);
    std::ranges::transform(NECK, figure->m_neck.begin(), find);
    const std::optional<std::size_t> handle = figure->m_grasps->find("handle");
    const std::optional<std::size_t> flat = figure->m_grasps->find("flat");
    if (!isComplete || !handle.has_value() || !flat.has_value()) {
        JUNK_LOG_ERROR(TAG, "createRiderFigureFailed: reason=incomplete");
        return nullptr;
    }
    figure->m_handle = *handle;
    figure->m_flat = *flat;
    return figure;
}

void RiderFigure::setBody(
    const Creator::BodyShape& body,
    std::span<const Creator::WornCloth> clothes,
    std::span<const Creator::FingerEnd> ends,
    float ground,
    float legLength) {
    m_points->fit(body, clothes);
    m_rest = body.m_joints;
    m_ends.assign(ends.begin(), ends.end());
    m_ground = ground;
    m_legLength = legLength;
    m_hips = lerp(m_rest[m_legs[0].m_from], m_rest[m_legs[1].m_from], 0.5f);

    const auto stretched = [&](const Limb& limb) {
        return length(m_rest[limb.m_hinge] - m_rest[limb.m_from]) + length(m_rest[limb.m_end] - m_rest[limb.m_hinge]);
    };
    const Vec3& hip = m_rest[m_legs[0].m_from];
    const Vec3& knee = m_rest[m_legs[0].m_hinge];
    float depth = 0.0f;
    float top = 0.0f;
    float front = 0.0f;
    for (const Vec3& point : body.m_cage) {
        top = std::max(top, point.y);
        if (point.y > m_hips.y - 0.14f && point.y < m_hips.y + 0.04f && std::abs(point.x) < 0.16f) {
            depth = std::max(depth, m_hips.z - point.z);
        }
        const float down = (hip.y - point.y) / (hip.y - knee.y);
        if (point.x > 0.0f && std::abs(down - THIGH_DOWN) < THIGH_AROUND) {
            front = std::max(front, point.z - between(hip.z, knee.z, down));
        }
    }
    m_measures = {
        .m_hipsStanding = m_hips.y - m_ground,
        .m_hipsSitting = USUAL_SITTING + DEPTH_COUNTS * std::max(depth - USUAL_DEPTH, 0.0f),
        .m_leg = stretched(m_legs[0]),
        .m_arm = stretched(m_arms[0]),
        .m_thigh = length(knee - hip),
        .m_thighFront = front,
        .m_trunk = m_rest[m_arms[0].m_from].y - m_hips.y,
        .m_sitting = top - m_hips.y};
}

const RiderMeasures& RiderFigure::measures() const noexcept {
    return m_measures;
}

Transform RiderFigure::wristOf(std::size_t side, const Transform& palm) const {
    return compose(palm, undone(m_points->onJoint(PALMS[side])));
}

Vec3 RiderFigure::ankleOf(std::size_t side, const Transform& ball) const {
    const Vec3& toes = m_rest[m_toes[side]];
    return ball.translation + rotate(ball.rotation, m_rest[m_legs[side].m_end] - Vec3{toes.x, m_ground, toes.z});
}

Transform RiderFigure::ballOf(std::size_t side, const Transform& ankle) const {
    const Vec3& toes = m_rest[m_toes[side]];
    const Vec3 toBall = Vec3{toes.x, m_ground, toes.z} - m_rest[m_legs[side].m_end];
    return {.translation = ankle.translation + rotate(ankle.rotation, toBall), .rotation = ankle.rotation};
}

Transform RiderFigure::standingBall(std::size_t side) const {
    constexpr float NARROWER = 0.62f;
    const Vec3& toes = m_rest[m_toes[side]];
    return {.translation = {NARROWER * toes.x, 0.0f, toes.z - m_hips.z}};
}

std::vector<Transform> RiderFigure::placed(const Vec3& hips, std::span<const Quat> locals) const {
    const std::span<const std::int16_t> parents = m_space.jointParents();
    std::vector<Transform> globals(m_rest.size());
    globals[0] = {.translation = hips + rotate(locals[0], m_rest[0] - m_hips), .rotation = locals[0]};
    for (std::size_t joint = 1; joint < globals.size(); ++joint) {
        const auto parent = static_cast<std::size_t>(parents[joint]);
        const Transform& from = globals[parent];
        globals[joint] = {
            .translation = from.translation + rotate(from.rotation, m_rest[joint] - m_rest[parent]),
            .rotation = normalize(from.rotation * locals[joint])};
    }
    return globals;
}

std::vector<Transform> RiderFigure::bendTrunk(const RiderPose& pose, std::span<Quat> locals) const {
    locals[0] = pose.m_hips.rotation;
    for (std::size_t index = 0; index < m_back.size(); ++index) {
        locals[m_back[index]] = bent(pose.m_back, BACK_SHARES[index]);
    }
    std::vector<Transform> globals = placed(pose.m_hips.translation, locals);
    const Quat wanted = normalize(conjugate(globals[m_back.back()].rotation) * pose.m_head);
    const float angle = 2.0f * std::acos(std::clamp(std::abs(wanted.w), 0.0f, 1.0f));
    Quat left = slerp(Quat::identity(), wanted, angle > HEAD_FURTHEST ? HEAD_FURTHEST / angle : 1.0f);
    for (std::size_t index = 0; index < m_neck.size(); ++index) {
        const Quat turn = slerp(Quat::identity(), left, NECK_SHARES[index]);
        locals[m_neck[index]] = turn;
        left = normalize(conjugate(turn) * left);
    }
    return globals;
}

std::array<Vec3, 2> RiderFigure::shoulders(const RiderPose& pose) const {
    std::vector<Quat> locals(m_rest.size(), Quat::identity());
    const std::vector<Transform> globals = bendTrunk(pose, locals);
    return {globals[m_arms[0].m_from].translation, globals[m_arms[1].m_from].translation};
}

Creator::FingerTurns RiderFigure::closedAround(std::size_t side, float radius) const {
    const float spacing = 2.0f * AROUND_PALM / static_cast<float>(AROUND_STEPS - 1);
    const Creator::GridBox box{
        .m_least = {-AROUND_PALM, -AROUND_PALM, -AROUND_PALM},
        .m_spacing = spacing,
        .m_size = {AROUND_STEPS, AROUND_STEPS, AROUND_STEPS}};
    std::vector<float> distances(box.count());
    for (int z = 0; z < AROUND_STEPS; ++z) {
        for (int y = 0; y < AROUND_STEPS; ++y) {
            const float along = box.m_least.y + spacing * static_cast<float>(y);
            const float up = box.m_least.z + spacing * static_cast<float>(z) - radius;
            const float distance = std::hypot(up, along) - radius;
            for (int x = 0; x < AROUND_STEPS; ++x) {
                distances[box.index(x, y, z)] = distance;
            }
        }
    }
    const Creator::Grip grip{
        .m_hand = static_cast<Creator::Hand>(side),
        .m_grasp = "handle",
        .m_around = Creator::DistanceField(box, std::move(distances))};
    return m_grasps->around(grip, m_points->onJoint(PALMS[side]), m_rest, m_ends);
}

Creator::FingerTurns RiderFigure::laidFlat(std::size_t side) const {
    return m_grasps->held(m_flat, static_cast<Creator::Hand>(side), 1.0f);
}

std::pair<Quat, Quat>
RiderFigure::limbTo(const Limb& limb, const Vec3& way, const Vec3& towards, const Vec3& hingeAtRest) const {
    const Vec3 upper = m_rest[limb.m_hinge] - m_rest[limb.m_from];
    const Vec3 lower = m_rest[limb.m_end] - m_rest[limb.m_hinge];
    const float upperLength = length(upper);
    const float lowerLength = length(lower);
    const float distance =
        std::clamp(length(way), 1.05f * std::abs(upperLength - lowerLength), STRAIGHTEST * (upperLength + lowerLength));
    const Vec3 along = normalize(way);
    const Vec3 aside = across(towards, along);
    const float cosine = std::clamp(
        (upperLength * upperLength + distance * distance - lowerLength * lowerLength) / (2.0f * upperLength * distance),
        -1.0f,
        1.0f);
    const Vec3 hinge = (along * cosine + aside * std::sqrt(1.0f - cosine * cosine)) * upperLength;
    const Vec3 normal = normalize(cross(aside, along));
    const auto turned = [&](const Vec3& atRest, const Vec3& wanted) {
        return normalize(framed(wanted, normal) * conjugate(framed(atRest, hingeAtRest)));
    };
    return {turned(upper, hinge), turned(lower, along * distance - hinge)};
}

std::pair<Quat, Quat> RiderFigure::legTo(const RiderPose& pose, std::size_t side) const {
    const Limb& leg = m_legs[side];
    const Vec3 hip = transformPoint(pose.m_hips, m_rest[leg.m_from] - m_hips);
    const Vec3 way = ankleOf(side, pose.m_balls[side]) - hip;
    const float outwards = side == 0 ? 1.0f : -1.0f;
    const Vec3 knee = bendsTo(pose.m_hips.rotation, way, Z_AXIS, outwards * pose.m_kneesOut[side]);
    return limbTo(leg, way, knee, X_AXIS);
}

std::pair<Quat, Quat> RiderFigure::armTo(const RiderPose& pose, std::size_t side, std::span<const Transform> globals)
    const {
    const Limb& arm = m_arms[side];
    const Vec3 hinge =
        normalize(cross(m_rest[arm.m_hinge] - m_rest[arm.m_from], m_rest[arm.m_end] - m_rest[arm.m_hinge]));
    const Vec3 way = wristOf(side, pose.m_palms[side]).translation - globals[arm.m_from].translation;
    const float out = (side == 0 ? -1.0f : 1.0f) * pose.m_elbowsOut[side];
    return limbTo(arm, way, bendsTo(globals[m_back.back()].rotation, way, Z_AXIS * -1.0f, out), hinge);
}

Vec3 RiderFigure::forearm(const RiderPose& pose, std::size_t side) const {
    std::vector<Quat> locals(m_rest.size(), Quat::identity());
    const Limb& arm = m_arms[side];
    return rotate(
        armTo(pose, side, bendTrunk(pose, locals)).second, normalize(m_rest[arm.m_end] - m_rest[arm.m_hinge]));
}

Quat RiderFigure::hangingFoot(const RiderPose& pose, std::size_t side) const {
    return legTo(pose, side).second * turnAbout(X_AXIS, FOOT_HANGS);
}

void RiderFigure::place(
    const Limb& limb,
    const Quat& parent,
    const std::pair<Quat, Quat>& bones,
    const Quat& end,
    std::span<Quat> locals) {
    locals[limb.m_from] = normalize(conjugate(parent) * bones.first);
    locals[limb.m_hinge] = normalize(conjugate(bones.first) * bones.second);
    locals[limb.m_end] = normalize(conjugate(bones.second) * end);
}

void RiderFigure::write(const RiderPose& pose, std::span<Transform> nodes) const {
    std::vector<Quat> locals(m_rest.size(), Quat::identity());
    std::vector<Transform> globals = bendTrunk(pose, locals);
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const Limb& leg = m_legs[side];
        const auto pelvis = static_cast<std::size_t>(m_space.jointParents()[leg.m_from]);
        place(leg, globals[pelvis].rotation, legTo(pose, side), pose.m_balls[side].rotation, locals);

        const Limb& arm = m_arms[side];
        const Transform wrist = wristOf(side, pose.m_palms[side]);
        const Transform& chest = globals[m_back.back()];
        const Vec3 shoulder = globals[arm.m_from].translation;
        const Vec3 way = wrist.translation - shoulder;
        const float far =
            std::clamp((length(way) / m_measures.m_arm - CLAVICLE_FROM) / (CLAVICLE_TO - CLAVICLE_FROM), 0.0f, 1.0f);
        const Vec3 base = globals[m_clavicles[side]].translation;
        const Quat full = turnBetween(shoulder - base, way);
        const float angle = 2.0f * std::acos(std::clamp(std::abs(full.w), 0.0f, 1.0f));
        const float share = angle > 1.0e-4f ? std::min(CLAVICLE_FURTHEST * far / angle, 1.0f) : 0.0f;
        const Quat raised = slerp(Quat::identity(), full, share);
        locals[m_clavicles[side]] = normalize(conjugate(chest.rotation) * raised * chest.rotation);
    }
    globals = placed(pose.m_hips.translation, locals);
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const Limb& arm = m_arms[side];
        const auto shoulder = static_cast<std::size_t>(m_space.jointParents()[arm.m_from]);
        const Quat hand = wristOf(side, pose.m_palms[side]).rotation;
        place(arm, globals[shoulder].rotation, armTo(pose, side, globals), hand, locals);
    }

    for (std::size_t joint = 0; joint < locals.size(); ++joint) {
        nodes[joint].rotation = locals[joint];
    }
    nodes[0].translation = (globals[0].translation + Vec3{0.0f, m_ground, 0.0f} - m_rest[0]) * (1.0f / m_legLength);
    const Creator::MotionRig& rig = m_library.rig();
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const Vec3 ankle = ankleOf(side, pose.m_balls[side]);
        const Vec3& hip = m_rest[m_legs[side].m_from];
        nodes[rig.m_ankles[side]].translation =
            Vec3{ankle.x - hip.x, pose.m_balls[side].translation.y - m_ground, ankle.z - hip.z} * (1.0f / m_legLength);
    }
    free(nodes);
}

void RiderFigure::free(std::span<Transform> nodes) const {
    for (const std::uint32_t hand : m_library.rig().m_hands) {
        nodes[hand].translation.x = 1.0f;
    }
}

}  // namespace MakersDozen::Riding
