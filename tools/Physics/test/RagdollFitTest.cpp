#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyEvaluator.h"
#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Character/RigReduction.h"
#include "MakersDozen/Tools/Physics/RagdollFit.h"

namespace MakersDozen::Tools::Physics {
namespace {

using Character::CharacterMesh;
using Character::JointLimitStyle;
using Character::MeshVertex;
using Character::RagdollProfile;
using Common::Vec3d;

constexpr double TOLERANCE = 1.0e-9;
constexpr double DEGREE = std::numbers::pi / 180.0;
constexpr double DENSITY = 1010.0;

CharacterMesh cube(double side) {
    CharacterMesh mesh;
    for (std::uint32_t corner = 0; corner < 8; ++corner) {
        MeshVertex vertex;
        vertex.m_position = {
            static_cast<float>((corner & 1U) != 0U ? side : 0.0),
            static_cast<float>((corner & 2U) != 0U ? side : 0.0),
            static_cast<float>((corner & 4U) != 0U ? side : 0.0)};
        mesh.m_vertices.push_back(vertex);
    }
    mesh.m_indices = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                      2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
    return mesh;
}

TEST(EnclosedVolumeTest, GivesTheVolumeOfAClosedOutwardMesh) {
    EXPECT_NEAR(enclosedVolume(cube(2.0)), 8.0, 1.0e-6);
}

TEST(EnclosedVolumeTest, IsNegativeForAnInsideOutMesh) {
    CharacterMesh mesh = cube(1.0);
    for (std::size_t corner = 0; corner < mesh.m_indices.size(); corner += 3) {
        std::swap(mesh.m_indices[corner + 1], mesh.m_indices[corner + 2]);
    }
    EXPECT_NEAR(enclosedVolume(mesh), -1.0, 1.0e-6);
}

class RagdollFitTest : public ::testing::Test {
protected:
    void SetUp() override {
        auto model = Character::AnnyModel::create(MD_TEST_ANNY_MODEL);
        ASSERT_TRUE(model) << model.error().m_message;
        m_model = std::move(model).value();
        auto reduction =
            Character::reduceRig(m_model->boneLabels(), m_model->boneParents(), Character::RigProfile::STANDARD);
        ASSERT_TRUE(reduction);
        const Character::RestBody body =
            Character::toGltfFrame(Character::evaluateRestBody(*m_model, Character::Phenotype{}));
        m_skeleton = Character::buildSkeleton(*m_model, body, reduction.value());
        m_mesh = Character::buildBodyMesh(*m_model, body, reduction.value());
    }

    [[nodiscard]] Ragdoll fit(RagdollProfile profile, JointLimitStyle limits = JointLimitStyle::DEFAULT) const {
        auto ragdoll = fitRagdoll(m_skeleton, m_mesh, profile, limits);
        EXPECT_TRUE(ragdoll) << (ragdoll ? std::string() : ragdoll.error().m_message);
        return ragdoll ? std::move(ragdoll).value() : Ragdoll{};
    }

    [[nodiscard]] Vec3d bonePosition(const std::string& name) const {
        const auto bone = std::ranges::find(m_skeleton.m_names, name);
        return m_skeleton.m_restPoses[static_cast<std::size_t>(bone - m_skeleton.m_names.begin())].translation;
    }

    [[nodiscard]] Common::Mat3d boneRotation(std::uint32_t bone) const {
        return m_skeleton.m_restPoses[bone].rotation;
    }

    [[nodiscard]] Vec3d worldCenter(const RagdollBody& body) const {
        const Common::RigidTransform& rest = m_skeleton.m_restPoses[body.m_bone];
        return Common::transformPoint(rest, body.m_center);
    }

    std::unique_ptr<Character::AnnyModel> m_model;
    Character::Skeleton m_skeleton;
    CharacterMesh m_mesh;
};

RagdollBody bodyNamed(const Ragdoll& ragdoll, const std::string& name) {
    const auto body = std::ranges::find(ragdoll.m_bodies, name, &RagdollBody::m_name);
    EXPECT_NE(body, ragdoll.m_bodies.end()) << name;
    return body == ragdoll.m_bodies.end() ? RagdollBody{} : *body;
}

TEST_F(RagdollFitTest, FullProfileHasSixteenBodiesWithParentsFirst) {
    const Ragdoll ragdoll = fit(RagdollProfile::FULL);
    ASSERT_EQ(ragdoll.m_bodies.size(), 16u);
    EXPECT_EQ(ragdoll.m_bodies[0].m_name, "pelvis");
    EXPECT_FALSE(ragdoll.m_bodies[0].m_parent);
    EXPECT_FALSE(ragdoll.m_bodies[0].m_joint);
    for (std::size_t index = 1; index < ragdoll.m_bodies.size(); ++index) {
        ASSERT_TRUE(ragdoll.m_bodies[index].m_parent) << ragdoll.m_bodies[index].m_name;
        EXPECT_LT(*ragdoll.m_bodies[index].m_parent, index);
        EXPECT_TRUE(ragdoll.m_bodies[index].m_joint);
    }
    const RagdollBody shin = bodyNamed(ragdoll, "shin.R");
    EXPECT_EQ(ragdoll.m_bodies[*shin.m_parent].m_name, "thigh.R");
    EXPECT_EQ(m_skeleton.m_names[shin.m_bone], "lowerleg01.R");
}

TEST_F(RagdollFitTest, ReducedProfileFoldsHandsAndFeetIntoTheirParents) {
    const Ragdoll full = fit(RagdollProfile::FULL);
    const Ragdoll reduced = fit(RagdollProfile::REDUCED);
    ASSERT_EQ(reduced.m_bodies.size(), 12u);
    for (const RagdollBody& body : reduced.m_bodies) {
        EXPECT_EQ(body.m_name.find("hand"), std::string::npos);
        EXPECT_EQ(body.m_name.find("foot"), std::string::npos);
    }
    EXPECT_NEAR(bodyNamed(reduced, "forearm.L").m_mass, full.m_mass * (1.62 + 0.61) / 100.0, 1.0e-6);
    EXPECT_NEAR(bodyNamed(reduced, "shin.R").m_mass, full.m_mass * (4.33 + 1.37) / 100.0, 1.0e-6);
    EXPECT_GT(
        Common::length(worldCenter(bodyNamed(reduced, "shin.R")) - bonePosition("lowerleg01.R")),
        Common::length(worldCenter(bodyNamed(full, "shin.R")) - bonePosition("lowerleg01.R")));
}

TEST_F(RagdollFitTest, TotalMassIsTheBodyVolumeAtBodyDensity) {
    const Ragdoll ragdoll = fit(RagdollProfile::FULL);
    EXPECT_NEAR(ragdoll.m_mass, enclosedVolume(m_mesh) * DENSITY, 1.0e-6);
    EXPECT_GT(ragdoll.m_mass, 45.0);
    EXPECT_LT(ragdoll.m_mass, 110.0);
    EXPECT_NEAR(bodyNamed(ragdoll, "thigh.L").m_mass, ragdoll.m_mass * 0.1416, 1.0e-6);
    EXPECT_NEAR(bodyNamed(ragdoll, "head").m_mass, ragdoll.m_mass * 0.0694, 1.0e-6);
}

TEST_F(RagdollFitTest, ThighCapsuleRunsFromHipToKnee) {
    const Ragdoll ragdoll = fit(RagdollProfile::FULL);
    const RagdollBody thigh = bodyNamed(ragdoll, "thigh.L");
    EXPECT_EQ(thigh.m_shape, BodyShape::CAPSULE);
    const Vec3d hip = bonePosition("upperleg01.L");
    const Vec3d knee = bonePosition("lowerleg01.L");
    const Vec3d axis = boneRotation(thigh.m_bone) * Common::column(Common::toMat3(thigh.m_rotation), 1);
    EXPECT_GT(std::abs(Common::dot(axis, Common::normalize(knee - hip))), 0.9);
    const double length = 2.0 * (thigh.m_halfHeight + thigh.m_radius);
    EXPECT_GT(length, 0.6 * Common::length(knee - hip));
    EXPECT_LT(length, 1.4 * Common::length(knee - hip));
    EXPECT_GT(thigh.m_radius, 0.04);
    EXPECT_LT(thigh.m_radius, 0.12);
    const Vec3d center = worldCenter(thigh);
    EXPECT_LT(center.y, hip.y);
    EXPECT_GT(center.y, knee.y);
}

TEST_F(RagdollFitTest, PelvisAndFeetAreBoxes) {
    const Ragdoll ragdoll = fit(RagdollProfile::FULL);
    for (const std::string name : {"pelvis", "foot.L", "foot.R"}) {
        const RagdollBody body = bodyNamed(ragdoll, name);
        EXPECT_EQ(body.m_shape, BodyShape::BOX) << name;
        EXPECT_GT(body.m_halfExtents.x, 0.01) << name;
        EXPECT_GT(body.m_halfExtents.y, 0.01) << name;
        EXPECT_GT(body.m_halfExtents.z, 0.01) << name;
    }
    const Vec3d foot = worldCenter(bodyNamed(ragdoll, "foot.L"));
    EXPECT_LT(foot.y, bonePosition("foot.L").y);
    EXPECT_GT(foot.z, bonePosition("foot.L").z);
}

Vec3d rotateAbout(const Vec3d& vector, const Vec3d& axis, double angle) {
    return vector * std::cos(angle) + Common::cross(axis, vector) * std::sin(angle) +
           axis * (Common::dot(axis, vector) * (1.0 - std::cos(angle)));
}

TEST_F(RagdollFitTest, KneesBendBackwardAndElbowsForward) {
    const Ragdoll ragdoll = fit(RagdollProfile::FULL);
    for (const auto& [name, forward] : std::array<std::pair<std::string, bool>, 4>{
             {{"shin.L", false}, {"shin.R", false}, {"forearm.L", true}, {"forearm.R", true}}}) {
        const RagdollBody body = bodyNamed(ragdoll, name);
        ASSERT_TRUE(body.m_joint);
        EXPECT_EQ(body.m_joint->m_kind, JointKind::HINGE) << name;
        const Common::Mat3d rotation = boneRotation(body.m_bone);
        const Vec3d axis = rotation * body.m_joint->m_axis;
        const Vec3d limb = worldCenter(body) - m_skeleton.m_restPoses[body.m_bone].translation;
        const Vec3d bent = rotateAbout(limb, axis, 0.5);
        if (forward) {
            EXPECT_GT(bent.z, limb.z) << name;
        } else {
            EXPECT_LT(bent.z, limb.z) << name;
        }
        EXPECT_NEAR(Common::dot(axis, rotation * body.m_joint->m_planeAxis), 0.0, 1.0e-9) << name;
    }
}

TEST_F(RagdollFitTest, AKneeGoesFromStraightToTheEndOfItsBend) {
    const RagdollJoint knee = *bodyNamed(fit(RagdollProfile::FULL), "shin.L").m_joint;
    const Vec3d thigh = bonePosition("lowerleg01.L") - bonePosition("upperleg01.L");
    const Vec3d shin = bonePosition("foot.L") - bonePosition("lowerleg01.L");
    const double bentAtRest = std::atan2(thigh.z, -thigh.y) - std::atan2(shin.z, -shin.y);
    EXPECT_NEAR(knee.m_minAngle, -bentAtRest, TOLERANCE);
    EXPECT_NEAR(knee.m_maxAngle, 145.0 * DEGREE - bentAtRest, TOLERANCE);
}

TEST_F(RagdollFitTest, AChestTurnsAsFarAsTheTwoJointsOfItsSpineTogether) {
    const RagdollBody chest = bodyNamed(fit(RagdollProfile::FULL), "chest");
    const RagdollJoint joint = *chest.m_joint;
    EXPECT_NEAR(joint.m_planeHalfCone, (40.0 + 24.0) / 2.0 * DEGREE, TOLERANCE);
    EXPECT_NEAR(joint.m_normalHalfCone, 22.0 * DEGREE, TOLERANCE);
    EXPECT_NEAR(joint.m_minAngle, -20.0 * DEGREE, TOLERANCE);
    EXPECT_NEAR(joint.m_maxAngle, 20.0 * DEGREE, TOLERANCE);
    const Common::Mat3d rest = boneRotation(chest.m_bone);
    const Vec3d up = rest * Common::toMat3(joint.m_swingCenter) * Common::transpose(rest) * Vec3d{0.0, 1.0, 0.0};
    EXPECT_NEAR(std::atan2(up.z, up.y), (40.0 - 24.0) / 2.0 * DEGREE, TOLERANCE);
    EXPECT_NEAR(std::abs((rest * joint.m_planeAxis).x), 0.0, TOLERANCE);
}

TEST_F(RagdollFitTest, AThighSwingsFurtherForwardsThanBackwards) {
    const RagdollBody thigh = bodyNamed(fit(RagdollProfile::FULL), "thigh.R");
    const RagdollJoint joint = *thigh.m_joint;
    EXPECT_NEAR(joint.m_planeHalfCone, (125.0 + 28.0) / 2.0 * DEGREE, TOLERANCE);
    EXPECT_NEAR(joint.m_normalHalfCone, (50.0 + 32.0) / 2.0 * DEGREE, TOLERANCE);
    const Common::Mat3d rest = boneRotation(thigh.m_bone);
    const Vec3d middle = rest * Common::toMat3(joint.m_swingCenter) * joint.m_axis;
    EXPECT_GT(middle.z, 0.5);
}

TEST_F(RagdollFitTest, SwingTwistAxesAreUnitAndPerpendicularWithTheTwistIntoTheBody) {
    const Ragdoll ragdoll = fit(RagdollProfile::FULL);
    for (const RagdollBody& body : ragdoll.m_bodies) {
        if (!body.m_joint || body.m_joint->m_kind != JointKind::SWING_TWIST) {
            continue;
        }
        EXPECT_NEAR(Common::length(body.m_joint->m_axis), 1.0, 1.0e-9) << body.m_name;
        EXPECT_NEAR(Common::length(body.m_joint->m_planeAxis), 1.0, 1.0e-9) << body.m_name;
        EXPECT_NEAR(Common::dot(body.m_joint->m_axis, body.m_joint->m_planeAxis), 0.0, 1.0e-9) << body.m_name;
        EXPECT_GT(Common::dot(body.m_joint->m_axis, body.m_center), 0.0) << body.m_name;
        EXPECT_LT(body.m_joint->m_minAngle, 0.0) << body.m_name;
        EXPECT_GT(body.m_joint->m_maxAngle, 0.0) << body.m_name;
    }
}

TEST_F(RagdollFitTest, ElderlyLimitsAreNarrower) {
    const Ragdoll adult = fit(RagdollProfile::FULL, JointLimitStyle::DEFAULT);
    const Ragdoll elder = fit(RagdollProfile::FULL, JointLimitStyle::ELDERLY);
    const RagdollJoint chest = *bodyNamed(adult, "chest").m_joint;
    const RagdollJoint elderChest = *bodyNamed(elder, "chest").m_joint;
    EXPECT_NEAR(elderChest.m_planeHalfCone, 0.75 * chest.m_planeHalfCone, TOLERANCE);
    EXPECT_NEAR(elderChest.m_maxAngle, 0.75 * chest.m_maxAngle, TOLERANCE);
    const RagdollJoint knee = *bodyNamed(adult, "shin.L").m_joint;
    const RagdollJoint elderKnee = *bodyNamed(elder, "shin.L").m_joint;
    EXPECT_NEAR(elderKnee.m_minAngle, knee.m_minAngle, TOLERANCE);
    EXPECT_NEAR(knee.m_maxAngle - elderKnee.m_maxAngle, 0.25 * 145.0 * DEGREE, TOLERANCE);
    const Ragdoll automatic = fit(RagdollProfile::FULL, JointLimitStyle::AUTO);
    EXPECT_NEAR(bodyNamed(automatic, "chest").m_joint->m_planeHalfCone, chest.m_planeHalfCone, TOLERANCE);
}

TEST_F(RagdollFitTest, MotorTorqueIsStrongAtTheCoreAndScalesWithMass) {
    const Ragdoll ragdoll = fit(RagdollProfile::FULL);
    EXPECT_NEAR(bodyNamed(ragdoll, "chest").m_joint->m_motorTorque, 300.0 * ragdoll.m_mass / 75.0, 1.0e-6);
    EXPECT_NEAR(bodyNamed(ragdoll, "hand.R").m_joint->m_motorTorque, 15.0 * ragdoll.m_mass / 75.0, 1.0e-6);
}

TEST_F(RagdollFitTest, RefusesASkeletonWithoutAnAnchorBone) {
    Character::Skeleton skeleton = m_skeleton;
    std::ranges::replace(skeleton.m_names, std::string("spine02"), std::string("spine02x"));
    const auto ragdoll = fitRagdoll(skeleton, m_mesh, RagdollProfile::FULL, JointLimitStyle::DEFAULT);
    ASSERT_FALSE(ragdoll);
    EXPECT_EQ(ragdoll.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
    EXPECT_NE(ragdoll.error().m_message.find("spine02"), std::string::npos);
}

TEST_F(RagdollFitTest, RefusesABodyWithTooFewVertices) {
    CharacterMesh mesh = m_mesh;
    const auto wrist = static_cast<std::uint32_t>(
        std::ranges::find(m_skeleton.m_names, std::string("wrist.L")) - m_skeleton.m_names.begin());
    const auto lowerArm = static_cast<std::uint32_t>(
        std::ranges::find(m_skeleton.m_names, std::string("lowerarm02.L")) - m_skeleton.m_names.begin());
    std::uint16_t lowerArmJoint = 0;
    for (std::size_t joint = 0; joint < m_skeleton.m_joints.size(); ++joint) {
        if (m_skeleton.m_joints[joint] == lowerArm) {
            lowerArmJoint = static_cast<std::uint16_t>(joint);
        }
    }
    for (MeshVertex& vertex : mesh.m_vertices) {
        std::uint32_t bone = m_skeleton.m_joints[vertex.m_joints[0]];
        while (static_cast<std::int32_t>(bone) != -1 && bone != wrist) {
            bone = static_cast<std::uint32_t>(m_skeleton.m_parents[bone]);
        }
        if (bone == wrist) {
            vertex.m_joints[0] = lowerArmJoint;
        }
    }
    const auto ragdoll = fitRagdoll(m_skeleton, mesh, RagdollProfile::FULL, JointLimitStyle::DEFAULT);
    ASSERT_FALSE(ragdoll);
    EXPECT_NE(ragdoll.error().m_message.find("hand.L"), std::string::npos);
    EXPECT_TRUE(fitRagdoll(m_skeleton, mesh, RagdollProfile::REDUCED, JointLimitStyle::DEFAULT));
}

TEST_F(RagdollFitTest, RefusesAMeshThatEnclosesNoVolume) {
    CharacterMesh mesh = m_mesh;
    for (std::size_t corner = 0; corner < mesh.m_indices.size(); corner += 3) {
        std::swap(mesh.m_indices[corner + 1], mesh.m_indices[corner + 2]);
    }
    const auto ragdoll = fitRagdoll(m_skeleton, mesh, RagdollProfile::FULL, JointLimitStyle::DEFAULT);
    ASSERT_FALSE(ragdoll);
    EXPECT_EQ(ragdoll.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST_F(RagdollFitTest, ComponentsCarryTheBodyAndItsJoint) {
    const Ragdoll ragdoll = fit(RagdollProfile::FULL);
    const RagdollBody forearm = bodyNamed(ragdoll, "forearm.L");
    const nlohmann::json components = ragdollComponents(ragdoll, forearm);
    const nlohmann::json& body = components.at("md.RagdollBody");
    EXPECT_EQ(body.at("name"), "forearm.L");
    EXPECT_EQ(body.at("parent"), "upperArm.L");
    EXPECT_EQ(body.at("shape"), "capsule");
    EXPECT_DOUBLE_EQ(body.at("mass").get<double>(), forearm.m_mass);
    EXPECT_DOUBLE_EQ(body.at("center").at(2).get<double>(), forearm.m_center.z);
    EXPECT_DOUBLE_EQ(body.at("rotation").at(3).get<double>(), forearm.m_rotation.w);
    const nlohmann::json& joint = components.at("md.RagdollJoint");
    EXPECT_EQ(joint.at("kind"), "hinge");
    EXPECT_DOUBLE_EQ(joint.at("maxAngle").get<double>(), forearm.m_joint->m_maxAngle);
    EXPECT_DOUBLE_EQ(joint.at("axis").at(0).get<double>(), forearm.m_joint->m_axis.x);
    EXPECT_DOUBLE_EQ(joint.at("motorTorque").get<double>(), forearm.m_joint->m_motorTorque);

    const nlohmann::json root = ragdollComponents(ragdoll, ragdoll.m_bodies[0]);
    EXPECT_EQ(root.at("md.RagdollBody").at("parent"), "");
    EXPECT_EQ(root.at("md.RagdollBody").at("shape"), "box");
    EXPECT_FALSE(root.contains("md.RagdollJoint"));
}

}  // namespace
}  // namespace MakersDozen::Tools::Physics
