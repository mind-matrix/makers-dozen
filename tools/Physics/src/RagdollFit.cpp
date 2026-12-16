#include "MakersDozen/Tools/Physics/RagdollFit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <string>
#include <utility>

namespace MakersDozen::Tools::Physics {

namespace {

using Common::Mat3d;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

/// Which way a positive hinge turn bends a limb, seen from the character, which faces +Z.
enum class Bend : std::uint8_t {
    NONE,
    FORWARD,
    BACKWARD,
};

/// One body of the full profile and the tables it takes its mass, limits and strength from. Limits and torques are
/// starting values to tune in play.
struct BodyDefinition {
    std::string_view m_name;
    std::string_view m_anchor;
    std::string_view m_parent;
    BodyShape m_shape;
    /// Percent of the body mass, after de Leva (1996): head with neck, upper, middle and lower trunk, upper arm,
    /// forearm, hand, thigh, shank and foot.
    double m_massPercent;
    JointKind m_joint;
    double m_planeHalfConeDegrees;
    double m_normalHalfConeDegrees;
    double m_minDegrees;
    double m_maxDegrees;
    Bend m_bend;
    /// Motor torque at `REFERENCE_MASS`, in newton metres.
    double m_motorTorque;
    /// Whether the reduced profile drops the body, folding it into its parent.
    bool m_fullOnly;
};

constexpr std::size_t BODY_COUNT = 16;

constexpr std::array<BodyDefinition, BODY_COUNT> BODIES{{
    {"pelvis", "root", "", BodyShape::BOX, 11.17, JointKind::SWING_TWIST, 0, 0, 0, 0, Bend::NONE, 0, false},
    {"lowerSpine",
     "spine04",
     "pelvis",
     BodyShape::CAPSULE,
     16.33,
     JointKind::SWING_TWIST,
     30,
     20,
     -20,
     20,
     Bend::NONE,
     300,
     false},
    {"chest",
     "spine02",
     "lowerSpine",
     BodyShape::CAPSULE,
     15.96,
     JointKind::SWING_TWIST,
     25,
     20,
     -25,
     25,
     Bend::NONE,
     300,
     false},
    {"head",
     "neck01",
     "chest",
     BodyShape::CAPSULE,
     6.94,
     JointKind::SWING_TWIST,
     50,
     40,
     -70,
     70,
     Bend::NONE,
     60,
     false},
    {"upperArm.L",
     "upperarm01.L",
     "chest",
     BodyShape::CAPSULE,
     2.71,
     JointKind::SWING_TWIST,
     80,
     80,
     -70,
     70,
     Bend::NONE,
     120,
     false},
    {"forearm.L",
     "lowerarm01.L",
     "upperArm.L",
     BodyShape::CAPSULE,
     1.62,
     JointKind::HINGE,
     0,
     0,
     0,
     145,
     Bend::FORWARD,
     60,
     false},
    {"hand.L",
     "wrist.L",
     "forearm.L",
     BodyShape::CAPSULE,
     0.61,
     JointKind::SWING_TWIST,
     60,
     25,
     -80,
     80,
     Bend::NONE,
     15,
     true},
    {"upperArm.R",
     "upperarm01.R",
     "chest",
     BodyShape::CAPSULE,
     2.71,
     JointKind::SWING_TWIST,
     80,
     80,
     -70,
     70,
     Bend::NONE,
     120,
     false},
    {"forearm.R",
     "lowerarm01.R",
     "upperArm.R",
     BodyShape::CAPSULE,
     1.62,
     JointKind::HINGE,
     0,
     0,
     0,
     145,
     Bend::FORWARD,
     60,
     false},
    {"hand.R",
     "wrist.R",
     "forearm.R",
     BodyShape::CAPSULE,
     0.61,
     JointKind::SWING_TWIST,
     60,
     25,
     -80,
     80,
     Bend::NONE,
     15,
     true},
    {"thigh.L",
     "upperleg01.L",
     "pelvis",
     BodyShape::CAPSULE,
     14.16,
     JointKind::SWING_TWIST,
     70,
     35,
     -35,
     35,
     Bend::NONE,
     300,
     false},
    {"shin.L",
     "lowerleg01.L",
     "thigh.L",
     BodyShape::CAPSULE,
     4.33,
     JointKind::HINGE,
     0,
     0,
     0,
     140,
     Bend::BACKWARD,
     200,
     false},
    {"foot.L", "foot.L", "shin.L", BodyShape::BOX, 1.37, JointKind::SWING_TWIST, 35, 20, -15, 15, Bend::NONE, 60, true},
    {"thigh.R",
     "upperleg01.R",
     "pelvis",
     BodyShape::CAPSULE,
     14.16,
     JointKind::SWING_TWIST,
     70,
     35,
     -35,
     35,
     Bend::NONE,
     300,
     false},
    {"shin.R",
     "lowerleg01.R",
     "thigh.R",
     BodyShape::CAPSULE,
     4.33,
     JointKind::HINGE,
     0,
     0,
     0,
     140,
     Bend::BACKWARD,
     200,
     false},
    {"foot.R", "foot.R", "shin.R", BodyShape::BOX, 1.37, JointKind::SWING_TWIST, 35, 20, -15, 15, Bend::NONE, 60, true},
}};

/// Average density of the human body in kilograms per cubic metre; a starting value.
constexpr double BODY_DENSITY = 1010.0;
/// The body mass the motor torques are given for, in kilograms.
constexpr double REFERENCE_MASS = 75.0;
/// How much of each range of motion elderly limits keep; a starting value.
constexpr double ELDERLY_RANGE = 0.75;
constexpr double PERCENT = 100.0;
/// The share of a body's vertices, along each fitted axis, left outside its shape at each end.
constexpr double SHAPE_TRIM = 0.02;
/// The share of a body's vertices within a capsule's radius of its axis.
constexpr double RADIUS_SHARE = 0.9;
constexpr std::size_t MIN_BODY_VERTICES = 8;
constexpr std::uint32_t NO_BODY = UINT32_MAX;
constexpr std::size_t JACOBI_SWEEPS = 32;
constexpr double DEGENERATE_LENGTH = 1.0e-6;
constexpr Vec3d SIDEWAYS{1.0, 0.0, 0.0};
constexpr Vec3d FORWARD{0.0, 0.0, 1.0};
constexpr std::size_t AXES = 3;

double radians(double degrees) {
    return degrees * std::numbers::pi / 180.0;
}

/// The eigenvectors of the symmetric matrix `a`, as the columns of a rotation, by decreasing eigenvalue.
Mat3d principalAxes(Mat3d a) {
    Mat3d vectors;
    for (std::size_t sweep = 0; sweep < JACOBI_SWEEPS; ++sweep) {
        for (std::size_t p = 0; p < AXES - 1; ++p) {
            for (std::size_t q = p + 1; q < AXES; ++q) {
                if (std::abs(a.m[p][q]) < 1.0e-15) {
                    continue;
                }
                const double theta = (a.m[q][q] - a.m[p][p]) / (2.0 * a.m[p][q]);
                const double t = (theta >= 0.0 ? 1.0 : -1.0) / (std::abs(theta) + std::sqrt(theta * theta + 1.0));
                const double c = 1.0 / std::sqrt(t * t + 1.0);
                const double s = t * c;
                for (std::size_t k = 0; k < AXES; ++k) {
                    const double akp = a.m[k][p];
                    const double akq = a.m[k][q];
                    a.m[k][p] = c * akp - s * akq;
                    a.m[k][q] = s * akp + c * akq;
                }
                for (std::size_t k = 0; k < AXES; ++k) {
                    const double apk = a.m[p][k];
                    const double aqk = a.m[q][k];
                    a.m[p][k] = c * apk - s * aqk;
                    a.m[q][k] = s * apk + c * aqk;
                }
                for (std::size_t k = 0; k < AXES; ++k) {
                    const double vkp = vectors.m[k][p];
                    const double vkq = vectors.m[k][q];
                    vectors.m[k][p] = c * vkp - s * vkq;
                    vectors.m[k][q] = s * vkp + c * vkq;
                }
            }
        }
    }
    std::array<std::size_t, AXES> order{0, 1, 2};
    std::ranges::sort(order, [&a](std::size_t left, std::size_t right) { return a.m[left][left] > a.m[right][right]; });
    const Vec3d first = Common::column(vectors, order[0]);
    const Vec3d second = Common::column(vectors, order[1]);
    return Common::fromColumns(first, second, Common::cross(first, second));
}

/// The value below which `share` of `values` lie.
double percentile(std::vector<double> values, double share) {
    const auto index = static_cast<std::size_t>(share * static_cast<double>(values.size() - 1));
    std::ranges::nth_element(values, values.begin() + static_cast<std::ptrdiff_t>(index));
    return values[index];
}

struct FittedShape {
    Vec3d m_center{};
    /// The shape's local axes in the world, as columns.
    Mat3d m_axes{};
    double m_radius = 0.0;
    double m_halfHeight = 0.0;
    Vec3d m_halfExtents{};
};

FittedShape fitShape(std::span<const Vec3d> points, BodyShape shape, const Vec3d& anchor) {
    Vec3d centroid{};
    for (const Vec3d& point : points) {
        centroid = centroid + point;
    }
    centroid = centroid / static_cast<double>(points.size());
    Mat3d covariance;
    covariance.m = {};
    for (const Vec3d& point : points) {
        const Vec3d d = point - centroid;
        const std::array<double, AXES> v{d.x, d.y, d.z};
        for (std::size_t row = 0; row < AXES; ++row) {
            for (std::size_t column = 0; column < AXES; ++column) {
                covariance.m[row][column] += v[row] * v[column];
            }
        }
    }
    Mat3d axes = principalAxes(covariance);
    Vec3d main = Common::column(axes, 0);
    Vec3d second = Common::column(axes, 1);
    if (Common::dot(centroid - anchor, main) < 0.0) {
        main = -main;
        second = -second;
    }

    FittedShape fitted;
    if (shape == BodyShape::BOX) {
        fitted.m_axes = Common::fromColumns(main, second, Common::cross(main, second));
        Vec3d center = centroid;
        std::array<double, AXES> halves{};
        for (std::size_t axis = 0; axis < AXES; ++axis) {
            const Vec3d direction = Common::column(fitted.m_axes, axis);
            std::vector<double> along;
            along.reserve(points.size());
            for (const Vec3d& point : points) {
                along.push_back(Common::dot(point - centroid, direction));
            }
            const double low = percentile(along, SHAPE_TRIM);
            const double high = percentile(along, 1.0 - SHAPE_TRIM);
            center = center + direction * ((low + high) * 0.5);
            halves[axis] = (high - low) * 0.5;
        }
        fitted.m_center = center;
        fitted.m_halfExtents = Vec3d{halves[0], halves[1], halves[2]};
        return fitted;
    }

    fitted.m_axes = Common::fromColumns(second, main, Common::cross(second, main));
    std::vector<double> along;
    std::vector<double> across;
    along.reserve(points.size());
    across.reserve(points.size());
    for (const Vec3d& point : points) {
        const Vec3d d = point - centroid;
        const double t = Common::dot(d, main);
        along.push_back(t);
        across.push_back(Common::length(d - main * t));
    }
    const double low = percentile(along, SHAPE_TRIM);
    const double high = percentile(along, 1.0 - SHAPE_TRIM);
    const double halfLength = (high - low) * 0.5;
    fitted.m_center = centroid + main * ((low + high) * 0.5);
    fitted.m_radius = std::min(percentile(across, RADIUS_SHARE), halfLength);
    fitted.m_halfHeight = halfLength - fitted.m_radius;
    return fitted;
}

/// `direction` scaled to unit length, or `fallback` when `direction` is too short to have one.
Vec3d unitOr(const Vec3d& direction, const Vec3d& fallback) {
    return Common::length(direction) > DEGENERATE_LENGTH ? Common::normalize(direction) : fallback;
}

/// `direction` without its part along the unit vector `axis`, scaled to unit length; `fallback` treated the same way
/// when nothing is left.
Vec3d perpendicular(const Vec3d& direction, const Vec3d& axis, const Vec3d& fallback) {
    const Vec3d left = direction - axis * Common::dot(direction, axis);
    if (Common::length(left) > DEGENERATE_LENGTH) {
        return Common::normalize(left);
    }
    return Common::normalize(fallback - axis * Common::dot(fallback, axis));
}

RagdollJoint fitJoint(const BodyDefinition& definition, const Vec3d& twist, double rangeScale, double massScale) {
    RagdollJoint joint;
    joint.m_kind = definition.m_joint;
    joint.m_motorTorque = definition.m_motorTorque * massScale;
    joint.m_minAngle = radians(definition.m_minDegrees) * rangeScale;
    joint.m_maxAngle = radians(definition.m_maxDegrees) * rangeScale;
    if (definition.m_joint == JointKind::HINGE) {
        const Vec3d bendTowards = definition.m_bend == Bend::FORWARD ? FORWARD : -FORWARD;
        joint.m_axis = unitOr(Common::cross(twist, bendTowards), SIDEWAYS);
        joint.m_planeAxis = perpendicular(twist, joint.m_axis, FORWARD);
        return joint;
    }
    joint.m_axis = twist;
    joint.m_planeAxis = perpendicular(SIDEWAYS, twist, FORWARD);
    joint.m_planeHalfCone = radians(definition.m_planeHalfConeDegrees) * rangeScale;
    joint.m_normalHalfCone = radians(definition.m_normalHalfConeDegrees) * rangeScale;
    return joint;
}

nlohmann::json vectorJson(const Vec3d& v) {
    return nlohmann::json::array({v.x, v.y, v.z});
}

}  // namespace

double enclosedVolume(const Character::CharacterMesh& mesh) {
    double volume = 0.0;
    for (std::size_t corner = 0; corner + 2 < mesh.m_indices.size(); corner += 3) {
        std::array<Vec3d, 3> p{};
        for (std::size_t i = 0; i < 3; ++i) {
            const std::array<float, 3>& position = mesh.m_vertices[mesh.m_indices[corner + i]].m_position;
            p[i] = Vec3d{position[0], position[1], position[2]};
        }
        volume += Common::dot(p[0], Common::cross(p[1], p[2]));
    }
    return volume / 6.0;
}

ToolResult<Ragdoll> fitRagdoll(
    const Character::Skeleton& skeleton,
    const Character::CharacterMesh& bodyMesh,
    Character::RagdollProfile profile,
    Character::JointLimitStyle limits) {
    const bool full = profile == Character::RagdollProfile::FULL;
    std::vector<const BodyDefinition*> definitions;
    std::vector<std::uint32_t> anchors;
    for (const BodyDefinition& definition : BODIES) {
        if (definition.m_fullOnly && !full) {
            continue;
        }
        const auto bone = std::ranges::find(skeleton.m_names, definition.m_anchor);
        if (bone == skeleton.m_names.end()) {
            return Common::toolFailure<Ragdoll>(
                ToolErrorCode::INVALID_ARGUMENT,
                "the ragdoll anchors " + std::string(definition.m_name) + " to bone " +
                    std::string(definition.m_anchor) + ", which the skeleton lacks");
        }
        definitions.push_back(&definition);
        anchors.push_back(static_cast<std::uint32_t>(bone - skeleton.m_names.begin()));
    }

    const std::size_t bones = skeleton.m_names.size();
    std::vector<std::uint32_t> bodyOfBone(bones, NO_BODY);
    for (std::size_t bone = 0; bone < bones; ++bone) {
        for (auto walk = static_cast<std::int32_t>(bone); walk >= 0 && bodyOfBone[bone] == NO_BODY;
             walk = skeleton.m_parents[static_cast<std::size_t>(walk)]) {
            const auto anchor = std::ranges::find(anchors, static_cast<std::uint32_t>(walk));
            if (anchor != anchors.end()) {
                bodyOfBone[bone] = static_cast<std::uint32_t>(anchor - anchors.begin());
            }
        }
    }

    std::vector<std::vector<Vec3d>> points(definitions.size());
    for (const Character::MeshVertex& vertex : bodyMesh.m_vertices) {
        const std::uint32_t bone = skeleton.m_joints[vertex.m_joints[0]];
        if (bodyOfBone[bone] != NO_BODY) {
            points[bodyOfBone[bone]].push_back(Vec3d{vertex.m_position[0], vertex.m_position[1], vertex.m_position[2]});
        }
    }

    const double totalMass = enclosedVolume(bodyMesh) * BODY_DENSITY;
    if (!(totalMass > 0.0)) {
        return Common::toolFailure<Ragdoll>(
            ToolErrorCode::INVALID_ARGUMENT, "the body mesh encloses no volume to take the ragdoll's mass from");
    }
    const double rangeScale = limits == Character::JointLimitStyle::ELDERLY ? ELDERLY_RANGE : 1.0;
    const double massScale = totalMass / REFERENCE_MASS;

    Ragdoll ragdoll;
    for (std::size_t index = 0; index < definitions.size(); ++index) {
        const BodyDefinition& definition = *definitions[index];
        if (points[index].size() < MIN_BODY_VERTICES) {
            return Common::toolFailure<Ragdoll>(
                ToolErrorCode::INVALID_ARGUMENT,
                "ragdoll body " + std::string(definition.m_name) + " has " + std::to_string(points[index].size()) +
                    " vertices, too few to fit its shape");
        }
        const Common::RigidTransform& rest = skeleton.m_restPoses[anchors[index]];
        const FittedShape fitted = fitShape(points[index], definition.m_shape, rest.translation);
        const Mat3d toBone = Common::transpose(rest.rotation);

        RagdollBody body;
        body.m_name = std::string(definition.m_name);
        body.m_bone = anchors[index];
        body.m_shape = definition.m_shape;
        body.m_center = toBone * (fitted.m_center - rest.translation);
        body.m_rotation = Common::toQuat(toBone * fitted.m_axes);
        body.m_radius = fitted.m_radius;
        body.m_halfHeight = fitted.m_halfHeight;
        body.m_halfExtents = fitted.m_halfExtents;
        double percent = definition.m_massPercent;
        for (const BodyDefinition& dropped : BODIES) {
            if (!full && dropped.m_fullOnly && dropped.m_parent == definition.m_name) {
                percent += dropped.m_massPercent;
            }
        }
        body.m_mass = totalMass * percent / PERCENT;
        if (!definition.m_parent.empty()) {
            for (std::size_t parent = 0; parent < index; ++parent) {
                if (definitions[parent]->m_name == definition.m_parent) {
                    body.m_parent = static_cast<std::uint32_t>(parent);
                }
            }
            const Vec3d twist = unitOr(fitted.m_center - rest.translation, Common::column(fitted.m_axes, 1));
            RagdollJoint joint = fitJoint(definition, twist, rangeScale, massScale);
            joint.m_axis = toBone * joint.m_axis;
            joint.m_planeAxis = toBone * joint.m_planeAxis;
            body.m_joint = joint;
        }
        ragdoll.m_mass += body.m_mass;
        ragdoll.m_bodies.push_back(std::move(body));
    }
    return ToolResult<Ragdoll>::success(std::move(ragdoll));
}

nlohmann::json ragdollComponents(const Ragdoll& ragdoll, const RagdollBody& body) {
    nlohmann::json bodyJson{
        {"name", body.m_name},
        {"shape", body.m_shape == BodyShape::BOX ? "box" : "capsule"},
        {"center", vectorJson(body.m_center)},
        {"rotation",
         nlohmann::json::array({body.m_rotation.x, body.m_rotation.y, body.m_rotation.z, body.m_rotation.w})},
        {"radius", body.m_radius},
        {"halfHeight", body.m_halfHeight},
        {"halfExtents", vectorJson(body.m_halfExtents)},
        {"mass", body.m_mass}};
    if (body.m_parent) {
        bodyJson["parent"] = ragdoll.m_bodies[*body.m_parent].m_name;
    }
    nlohmann::json components{{std::string(BODY_COMPONENT), std::move(bodyJson)}};
    if (body.m_joint) {
        const RagdollJoint& joint = *body.m_joint;
        components[std::string(JOINT_COMPONENT)] = nlohmann::json{
            {"kind", joint.m_kind == JointKind::HINGE ? "hinge" : "swingTwist"},
            {"axis", vectorJson(joint.m_axis)},
            {"planeAxis", vectorJson(joint.m_planeAxis)},
            {"minAngle", joint.m_minAngle},
            {"maxAngle", joint.m_maxAngle},
            {"planeHalfCone", joint.m_planeHalfCone},
            {"normalHalfCone", joint.m_normalHalfCone},
            {"motorTorque", joint.m_motorTorque}};
    }
    return components;
}

}  // namespace MakersDozen::Tools::Physics
