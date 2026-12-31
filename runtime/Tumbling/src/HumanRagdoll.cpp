#include "MakersDozen/Tumbling/HumanRagdoll.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <string_view>
#include <utility>

#include "Junk/Assets/JunkFormat.h"
#include "Junk/Core/Vec4.h"
#include "MakersDozen/Character/RagdollComponents.h"

namespace MakersDozen::Tumbling {

namespace {

using Character::BodyShape;
using Character::JointKind;
using Character::RagdollBodyComponent;
using Character::RagdollJointComponent;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr Vec3 X_AXIS{1.0f, 0.0f, 0.0f};
constexpr Vec3 Y_AXIS{0.0f, 1.0f, 0.0f};
constexpr Vec3 Z_AXIS{0.0f, 0.0f, 1.0f};
constexpr std::size_t NONE = PART_COUNT;

constexpr std::size_t at(BodyPart part) {
    return static_cast<std::size_t>(part);
}

/// A part, what it hangs from, the joint between them, the joint at its end, and how strong the muscles of that joint
/// are at most, in newton metres.
struct PartOf {
    std::string_view m_name;
    BodyPart m_parent;
    std::string_view m_joint;
    std::string_view m_end;
    float m_torque;
};

constexpr std::array<PartOf, PART_COUNT> PARTS{
    {{"pelvis", BodyPart::COUNT, "root", "spine03", 0.0f},
     {"belly", BodyPart::PELVIS, "spine03", "spine02", 220.0f},
     {"chest", BodyPart::BELLY, "spine02", "neck01", 220.0f},
     {"head", BodyPart::CHEST, "neck02", "head", 40.0f},
     {"left upper arm", BodyPart::CHEST, "upperarm01.L", "lowerarm01.L", 60.0f},
     {"left forearm", BodyPart::LEFT_UPPER_ARM, "lowerarm01.L", "wrist.L", 45.0f},
     {"left hand", BodyPart::LEFT_FOREARM, "wrist.L", "finger3-1.L", 10.0f},
     {"right upper arm", BodyPart::CHEST, "upperarm01.R", "lowerarm01.R", 60.0f},
     {"right forearm", BodyPart::RIGHT_UPPER_ARM, "lowerarm01.R", "wrist.R", 45.0f},
     {"right hand", BodyPart::RIGHT_FOREARM, "wrist.R", "finger3-1.R", 10.0f},
     {"left thigh", BodyPart::PELVIS, "upperleg01.L", "lowerleg01.L", 200.0f},
     {"left shin", BodyPart::LEFT_THIGH, "lowerleg01.L", "foot.L", 160.0f},
     {"left foot", BodyPart::LEFT_SHIN, "foot.L", "toe2-1.L", 60.0f},
     {"right thigh", BodyPart::PELVIS, "upperleg01.R", "lowerleg01.R", 200.0f},
     {"right shin", BodyPart::RIGHT_THIGH, "lowerleg01.R", "foot.R", 160.0f},
     {"right foot", BodyPart::RIGHT_SHIN, "foot.R", "toe2-1.R", 60.0f}}};

/// The joints that bend together with that of a part, from its parent on, and how much of the bend each takes: as much
/// as leaves the end of the part about where it would be if only the joint of the part bent.
struct BendOf {
    BodyPart m_part;
    std::array<std::string_view, 4> m_joints;
    std::array<float, 4> m_shares;
};

constexpr std::array<BendOf, 3> BENDS{
    {{BodyPart::BELLY, {"spine04", "spine03"}, {0.25f, 0.75f}},
     {BodyPart::CHEST, {"spine02", "spine01"}, {0.8f, 0.2f}},
     {BodyPart::HEAD, {"neck01", "neck02", "neck03", "head"}, {0.35f, 0.25f, 0.2f, 0.2f}}}};

/// The joints whose skin says nothing about how thick the part under them is.
constexpr std::array<std::string_view, 4> BETWEEN_PARTS{"clavicle.L", "clavicle.R", "shoulder01.L", "shoulder01.R"};

/// How dense a body is, in kilograms a cubic metre.
constexpr float DENSITY = 985.0f;
/// Which of all places on the skin of a part, ordered along an axis, count as its sides, its back and its front, and
/// as the outside of a limb.
constexpr float SIDES = 0.1f;
constexpr float FRONT = 0.03f;
constexpr float OUTSIDE = 0.6f;
/// Above which share of its height the head is only skull.
constexpr float ABOVE_EYES = 0.6f;
/// How far bodies sink into one another where they lie, in metres.
constexpr float SINKS = 0.02f;
/// How thick limbs are at least, in metres, and thighs at most, against how far apart they are.
constexpr float THINNEST = 0.02f;
constexpr float THIGHS_APART = 0.46f;

/// How far joints turn, in radians: the spine ahead, back and aside, and about itself.
constexpr float SPINE_AHEAD = 0.55f;
constexpr float SPINE_BACK = 0.2f;
constexpr float SPINE_ASIDE = 0.25f;
constexpr float SPINE_TWIST = 0.3f;
constexpr float NECK_AHEAD = 0.3f;
constexpr float NECK_BACK = 0.6f;
constexpr float NECK_ASIDE = 0.45f;
constexpr float NECK_TWIST = 0.9f;
constexpr float SHOULDER_CONE = 1.25f;
constexpr float SHOULDER_TWIST = 0.8f;
constexpr float WRIST_CONE = 0.7f;
constexpr float WRIST_ASIDE = 0.3f;
constexpr float WRIST_TWIST = 1.0f;
constexpr float HIP_BENDS = 1.05f;
constexpr float HIP_ASIDE = 0.45f;
constexpr float HIP_TWIST = 0.4f;
constexpr float ELBOW_BENDS = 2.4f;
constexpr float KNEE_BENDS = 2.3f;
constexpr float LEAST_BENT = 0.04f;
constexpr float TOES_UP = 0.35f;
constexpr float TOES_DOWN = 0.75f;

/// Around which way the left upper arm and the left thigh swing.
constexpr Vec3 ARM_SWINGS{0.55f, -0.40f, 0.62f};
constexpr Vec3 THIGH_SWINGS{0.12f, -0.72f, 0.60f};

/// Which way the left upper arm goes in the chest while someone braces for a fall, and how far joints bend then.
constexpr Vec3 ARM_BRACES{0.42f, -0.35f, 0.84f};
constexpr float ELBOW_BRACES = 1.1f;
constexpr float HIP_BRACES = 0.55f;
constexpr float KNEE_BRACES = 0.75f;
constexpr float SPINE_BRACES = 0.22f;
constexpr float NECK_BRACES = 0.55f;

/// How much room there is within the skin that `triangles` make of `points`, in cubic metres.
float volumeOf(std::span<const Vec3> points, std::span<const std::uint32_t> triangles) {
    float volume = 0.0f;
    for (std::size_t corner = 0; corner + 2 < triangles.size(); corner += 3) {
        volume += dot(points[triangles[corner]], cross(points[triangles[corner + 1]], points[triangles[corner + 2]]));
    }
    return volume / 6.0f;
}

/// The shortest turn from the unit vector `from` to the unit vector `to`.
Quat turnBetween(const Vec3& from, const Vec3& to) {
    const float cosine = dot(from, to);
    if (cosine < -0.9999f) {
        const Vec3 axis = normalize(cross(from, std::abs(from.y) < 0.9f ? Y_AXIS : X_AXIS));
        return {axis.x, axis.y, axis.z, 0.0f};
    }
    const Vec3 axis = cross(from, to);
    return normalize(Quat{axis.x, axis.y, axis.z, 1.0f + cosine});
}

Junk::Core::Vec4 asVector(const Quat& turn) {
    return {turn.x, turn.y, turn.z, turn.w};
}

/// What of `towards` is across the unit vector `along`, as a unit vector.
Vec3 across(const Vec3& towards, const Vec3& along) {
    return normalize(towards - along * dot(towards, along));
}

Vec3 mirrored(const Vec3& left, bool isRight) {
    return {isRight ? -left.x : left.x, left.y, left.z};
}

/// The value below which `share` of all `values` are.
float quantile(std::vector<float>& values, float share) {
    const auto place = static_cast<std::ptrdiff_t>(share * static_cast<float>(values.size() - 1));
    std::ranges::nth_element(values, values.begin() + place);
    return values[static_cast<std::size_t>(place)];
}

/// The least and the largest of the `axis` of `points`, but for `share` of them on either side.
std::pair<float, float> extent(std::span<const Vec3> points, float Vec3::*axis, float share) {
    std::vector<float> values;
    values.reserve(points.size());
    for (const Vec3& point : points) {
        values.push_back(point.*axis);
    }
    const float low = quantile(values, share);
    return {low, quantile(values, 1.0f - share)};
}

/// The box around `skin`, whose joint is at `joint` and which goes from the height `low` to `high`.
RagdollBodyComponent boxAround(std::span<const Vec3> skin, const Vec3& joint, float low, float high) {
    const auto [right, left] = extent(skin, &Vec3::x, SIDES);
    const auto [behind, ahead] = extent(skin, &Vec3::z, FRONT);
    const float back = behind - SINKS;
    const float front = ahead + SINKS;
    RagdollBodyComponent body;
    body.m_shape = BodyShape::BOX;
    body.m_halfExtents = Vec3{left - right, high - low, front - back} * 0.5f;
    body.m_center = Vec3{left + right, high + low, front + back} * 0.5f - joint;
    const Vec3& half = body.m_halfExtents;
    body.m_mass = DENSITY * 8.0f * half.x * half.y * half.z * (std::numbers::pi_v<float> / 4.0f);
    return body;
}

/// The capsule around the bone from `from` to `to`, as thick as `skin` but no thicker than `most`.
RagdollBodyComponent capsuleAround(std::span<const Vec3> skin, const Vec3& from, const Vec3& to, float most) {
    const float long_ = length(to - from);
    const Vec3 along = (to - from) * (1.0f / long_);
    std::vector<float> away;
    away.reserve(skin.size());
    for (const Vec3& point : skin) {
        const Vec3 off = point - from;
        away.push_back(length(off - along * dot(off, along)));
    }
    RagdollBodyComponent body;
    body.m_radius = std::clamp(quantile(away, OUTSIDE) + SINKS, THINNEST, most);
    body.m_halfHeight = std::max(0.5f * long_ - 0.6f * body.m_radius, 0.0f);
    body.m_center = along * (0.5f * long_);
    body.m_rotation = asVector(turnBetween(Y_AXIS, along));
    body.m_mass = DENSITY * std::numbers::pi_v<float> * body.m_radius * body.m_radius * long_;
    return body;
}

/// A joint about whose bone, which goes `along` at rest, a part twists up to `twist` to either side while it swings
/// around `middle`, up to `inPlane` towards `plane` and back, and up to `aside`.
RagdollJointComponent
swings(const Vec3& along, const Vec3& middle, const Vec3& plane, float inPlane, float aside, float twist) {
    RagdollJointComponent joint;
    joint.m_kind = JointKind::SWING_TWIST;
    joint.m_axis = along;
    joint.m_planeAxis = across(plane, along);
    joint.m_swingCenter = asVector(turnBetween(along, middle));
    joint.m_planeHalfCone = inPlane;
    joint.m_normalHalfCone = aside;
    joint.m_minAngle = -twist;
    joint.m_maxAngle = twist;
    return joint;
}

/// A joint that turns from `least` to `most` about `axis` a part which goes `along` at rest.
RagdollJointComponent bends(const Vec3& axis, const Vec3& along, float least, float most) {
    RagdollJointComponent joint;
    joint.m_kind = JointKind::HINGE;
    joint.m_axis = axis;
    joint.m_planeAxis = across(along, axis);
    joint.m_minAngle = least;
    joint.m_maxAngle = most;
    return joint;
}

/// A joint of the trunk, which goes up from it.
RagdollJointComponent leans(float ahead, float back, float aside, float twist) {
    const Vec3 middle = rotate(Quat::fromAxisAngle(X_AXIS, 0.5f * (ahead - back)), Y_AXIS);
    return swings(Y_AXIS, middle, Z_AXIS, 0.5f * (ahead + back), aside, twist);
}

bool isRight(std::size_t part) {
    return (part >= at(BodyPart::RIGHT_UPPER_ARM) && part <= at(BodyPart::RIGHT_HAND)) ||
           part >= at(BodyPart::RIGHT_THIGH);
}

}  // namespace

std::optional<HumanRagdoll> HumanRagdoll::create(const Creator::BodySpace& space) {
    HumanRagdoll ragdoll;
    ragdoll.m_space = &space;
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        const std::optional<std::size_t> joint = space.findJoint(PARTS[part].m_joint);
        const std::optional<std::size_t> end = space.findJoint(PARTS[part].m_end);
        if (!joint.has_value() || !end.has_value()) {
            return std::nullopt;
        }
        ragdoll.m_joints[part] = *joint;
        ragdoll.m_ends[part] = *end;
        ragdoll.m_bends[part] = {.m_joints = {*joint}, .m_shares = {1.0f}, .m_count = 1};
        const std::size_t parent = at(PARTS[part].m_parent);
        ragdoll.m_rig.m_parents.push_back(parent == NONE ? Junk::Assets::NO_INDEX : static_cast<std::uint32_t>(parent));
    }
    for (const BendOf& bend : BENDS) {
        Bend& own = ragdoll.m_bends[at(bend.m_part)];
        own = {.m_shares = bend.m_shares};
        for (const std::string_view name : bend.m_joints) {
            const std::optional<std::size_t> joint = name.empty() ? std::nullopt : space.findJoint(name);
            if (!name.empty() && !joint.has_value()) {
                return std::nullopt;
            }
            if (joint.has_value()) {
                own.m_joints[own.m_count++] = *joint;
            }
        }
    }
    return ragdoll;
}

void HumanRagdoll::setBody(const Creator::BodyShape& body) {
    const std::span<const std::int16_t> parents = m_space->jointParents();
    std::vector<std::size_t> partOf(parents.size(), NONE);
    for (std::size_t joint = 0; joint < parents.size(); ++joint) {
        const auto own = std::ranges::find(m_joints, joint);
        if (own != m_joints.end()) {
            partOf[joint] = static_cast<std::size_t>(own - m_joints.begin());
        } else if (
            parents[joint] >= 0 && std::ranges::find(BETWEEN_PARTS, m_space->jointName(joint)) == BETWEEN_PARTS.end()) {
            partOf[joint] = partOf[static_cast<std::size_t>(parents[joint])];
        }
    }

    std::array<std::vector<Vec3>, PART_COUNT> skin;
    const std::span<const Creator::JointInfluences> influences = m_space->surface().influences();
    for (std::size_t vertex = 0; vertex < influences.size(); ++vertex) {
        const Creator::JointInfluences& own = influences[vertex];
        const auto strongest = std::ranges::max_element(own.m_weights) - own.m_weights.begin();
        const std::size_t part = partOf[own.m_joints[static_cast<std::size_t>(strongest)]];
        if (part != NONE) {
            skin[part].push_back(body.m_surface.m_positions[vertex]);
        }
    }

    m_rest.assign(PART_COUNT, {});
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        const std::size_t parent = at(PARTS[part].m_parent);
        const Vec3& joint = body.m_joints[m_joints[part]];
        m_rest[part].translation = parent == NONE ? joint : joint - body.m_joints[m_joints[parent]];
        m_ways[part] = normalize(body.m_joints[m_ends[part]] - joint);
    }
    describe(body, skin);
}

void HumanRagdoll::describe(const Creator::BodyShape& body, const std::array<std::vector<Vec3>, PART_COUNT>& skin) {
    const auto joint = [&](BodyPart part) { return body.m_joints[m_joints[at(part)]]; };
    const float thighs = THIGHS_APART * std::abs(joint(BodyPart::LEFT_THIGH).x - joint(BodyPart::RIGHT_THIGH).x);
    m_description.m_parts.clear();
    for (std::size_t index = 0; index < PART_COUNT; ++index) {
        const Vec3& from = body.m_joints[m_joints[index]];
        const Vec3& to = body.m_joints[m_ends[index]];
        const Vec3& along = m_ways[index];
        const bool right = isRight(index);
        Character::RagdollPart part;
        part.m_node = static_cast<std::uint32_t>(index);
        switch (static_cast<BodyPart>(index)) {
            case BodyPart::PELVIS: {
                const float low = extent(skin[index], &Vec3::y, FRONT).first;
                part.m_body = boxAround(skin[index], from, low, to.y);
                break;
            }
            case BodyPart::BELLY:
                part.m_body = boxAround(skin[index], from, from.y, to.y);
                part.m_joint = leans(SPINE_AHEAD, SPINE_BACK, SPINE_ASIDE, SPINE_TWIST);
                break;
            case BodyPart::CHEST:
                part.m_body = boxAround(skin[index], from, from.y, to.y);
                part.m_joint = leans(SPINE_AHEAD, SPINE_BACK, SPINE_ASIDE, SPINE_TWIST);
                break;
            case BodyPart::HEAD: {
                const float high = extent(skin[index], &Vec3::y, 0.0f).second;
                std::vector<Vec3> skull;
                std::ranges::copy_if(skin[index], std::back_inserter(skull), [&](const Vec3& point) {
                    return point.y > std::lerp(to.y, high, ABOVE_EYES);
                });
                const auto [back, front] = extent(skull, &Vec3::z, 0.0f);
                part.m_body.m_radius = 0.5f * (front - back);
                part.m_body.m_halfHeight = std::max(0.5f * (high - to.y) - part.m_body.m_radius, 0.01f);
                part.m_body.m_center =
                    Vec3{0.0f, high - part.m_body.m_radius - part.m_body.m_halfHeight, 0.5f * (front + back)} - from;
                part.m_body.m_mass =
                    DENSITY * std::numbers::pi_v<float> * part.m_body.m_radius * part.m_body.m_radius * (high - to.y);
                part.m_joint = leans(NECK_AHEAD, NECK_BACK, NECK_ASIDE, NECK_TWIST);
                break;
            }
            case BodyPart::LEFT_UPPER_ARM:
            case BodyPart::RIGHT_UPPER_ARM:
                part.m_body = capsuleAround(skin[index], from, to, 0.5f * length(to - from));
                part.m_joint = swings(
                    along,
                    normalize(mirrored(ARM_SWINGS, right)),
                    Z_AXIS,
                    SHOULDER_CONE,
                    SHOULDER_CONE,
                    SHOULDER_TWIST);
                break;
            case BodyPart::LEFT_THIGH:
            case BodyPart::RIGHT_THIGH:
                part.m_body = capsuleAround(skin[index], from, to, thighs);
                part.m_joint =
                    swings(along, normalize(mirrored(THIGH_SWINGS, right)), Z_AXIS, HIP_BENDS, HIP_ASIDE, HIP_TWIST);
                break;
            case BodyPart::LEFT_FOREARM:
            case BodyPart::RIGHT_FOREARM: {
                const Vec3& upper = m_ways[at(PARTS[index].m_parent)];
                m_hinges[index] = normalize(cross(upper, along));
                const float bent = std::acos(std::clamp(dot(upper, along), -1.0f, 1.0f));
                part.m_body = capsuleAround(skin[index], from, to, 0.5f * length(to - from));
                part.m_joint = bends(m_hinges[index], along, LEAST_BENT - bent, ELBOW_BENDS - bent);
                break;
            }
            case BodyPart::LEFT_SHIN:
            case BodyPart::RIGHT_SHIN: {
                const Vec3& thigh = m_ways[at(PARTS[index].m_parent)];
                m_hinges[index] = across(X_AXIS, along);
                const float bent = std::atan2(dot(cross(thigh, along), m_hinges[index]), dot(thigh, along));
                part.m_body = capsuleAround(skin[index], from, to, 0.5f * length(to - from));
                part.m_joint = bends(m_hinges[index], along, std::min(LEAST_BENT - bent, 0.0f), KNEE_BENDS - bent);
                break;
            }
            case BodyPart::LEFT_HAND:
            case BodyPart::RIGHT_HAND: {
                part.m_body = capsuleAround(skin[index], from, from + (to - from) * 1.8f, 0.05f);
                const Vec3 palm = normalize(cross(m_hinges[at(PARTS[index].m_parent)], along));
                part.m_joint = swings(along, along, palm, WRIST_CONE, WRIST_ASIDE, WRIST_TWIST);
                break;
            }
            case BodyPart::LEFT_FOOT:
            case BodyPart::RIGHT_FOOT: {
                const auto [low, high] = extent(skin[index], &Vec3::y, FRONT);
                part.m_body = boxAround(skin[index], from, low - SINKS, std::min(high, from.y));
                m_hinges[index] = across(X_AXIS, along);
                part.m_joint = bends(m_hinges[index], along, -TOES_UP, TOES_DOWN);
                break;
            }
            case BodyPart::COUNT:
                break;
        }
        part.m_body.m_name = PARTS[index].m_name;
        if (part.m_joint.has_value()) {
            part.m_parent = static_cast<std::uint32_t>(at(PARTS[index].m_parent));
            part.m_body.m_parent = PARTS[at(PARTS[index].m_parent)].m_name;
            part.m_joint->m_motorTorque = PARTS[index].m_torque;
        }
        m_description.m_parts.push_back(std::move(part));
    }

    float parts = 0.0f;
    for (const Character::RagdollPart& part : m_description.m_parts) {
        parts += part.m_body.m_mass;
    }
    const float whole = DENSITY * volumeOf(body.m_surface.m_positions, m_space->surface().corners());
    for (Character::RagdollPart& part : m_description.m_parts) {
        part.m_body.m_mass *= whole / parts;
    }
}

const Junk::Animation::Rig& HumanRagdoll::rig() const noexcept {
    return m_rig;
}

std::span<const Transform> HumanRagdoll::restPose() const noexcept {
    return m_rest;
}

const Character::RagdollDescription& HumanRagdoll::description() const noexcept {
    return m_description;
}

PartPlaces HumanRagdoll::partsOf(std::span<const Transform> globals, const Transform& place) const {
    PartPlaces parts{};
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        const std::size_t joint = m_joints[part];
        const std::size_t turned = m_bends[part].m_joints[m_bends[part].m_count - 1];
        parts[part] = {
            .translation = transformPoint(place, globals[joint].translation),
            .rotation = normalize(place.rotation * globals[turned].rotation)};
    }
    return parts;
}

std::array<Transform, PART_COUNT> HumanRagdoll::braced(const PartPlaces& parts, float ahead, float share) const {
    std::array<Transform, PART_COUNT> pose{};
    pose[0] = parts[0];
    for (std::size_t part = 1; part < PART_COUNT; ++part) {
        const Quat now = conjugate(parts[at(PARTS[part].m_parent)].rotation) * parts[part].rotation;
        Quat then = Quat::identity();
        switch (static_cast<BodyPart>(part)) {
            case BodyPart::BELLY:
            case BodyPart::CHEST:
                then = Quat::fromAxisAngle(X_AXIS, SPINE_BRACES);
                break;
            case BodyPart::HEAD:
                then = Quat::fromAxisAngle(X_AXIS, -NECK_BRACES * ahead);
                break;
            case BodyPart::LEFT_UPPER_ARM:
            case BodyPart::RIGHT_UPPER_ARM:
                then = turnBetween(m_ways[part], normalize(mirrored(ARM_BRACES, isRight(part))));
                break;
            case BodyPart::LEFT_FOREARM:
            case BodyPart::RIGHT_FOREARM:
                then = Quat::fromAxisAngle(m_hinges[part], ELBOW_BRACES);
                break;
            case BodyPart::LEFT_THIGH:
            case BodyPart::RIGHT_THIGH:
                then = Quat::fromAxisAngle(X_AXIS, -HIP_BRACES);
                break;
            case BodyPart::LEFT_SHIN:
            case BodyPart::RIGHT_SHIN:
                then = Quat::fromAxisAngle(m_hinges[part], KNEE_BRACES);
                break;
            default:
                break;
        }
        pose[part] = {.translation = m_rest[part].translation, .rotation = slerp(now, then, share)};
    }
    return pose;
}

void HumanRagdoll::turnJoints(const PartPlaces& parts, std::span<Quat> locals) const {
    locals[m_joints[0]] = parts[0].rotation;
    for (std::size_t part = 1; part < PART_COUNT; ++part) {
        const std::size_t parent = at(PARTS[part].m_parent);
        const Bend& bend = m_bends[part];
        const Quat above = between(m_bends[parent].m_joints[m_bends[parent].m_count - 1], bend.m_joints[0], locals);
        const Quat turn = normalize(conjugate(parts[parent].rotation * above) * parts[part].rotation);
        for (std::size_t index = 0; index < bend.m_count; ++index) {
            locals[bend.m_joints[index]] = slerp(Quat::identity(), turn, bend.m_shares[index]);
        }
    }
}

Quat HumanRagdoll::between(std::size_t from, std::size_t to, std::span<const Quat> locals) const {
    Quat turn = Quat::identity();
    const std::span<const std::int16_t> parents = m_space->jointParents();
    for (std::int16_t joint = parents[to]; joint >= 0 && static_cast<std::size_t>(joint) != from;
         joint = parents[static_cast<std::size_t>(joint)]) {
        turn = locals[static_cast<std::size_t>(joint)] * turn;
    }
    return turn;
}

}  // namespace MakersDozen::Tumbling
