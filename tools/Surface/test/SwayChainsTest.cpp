#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Surface/ClothingFit.h"
#include "MakersDozen/Tools/Surface/SwayChains.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr std::uint32_t ROOT = 0;
constexpr std::uint32_t NECK = 1;
constexpr std::uint32_t HEAD = 2;
constexpr std::uint16_t NECK_JOINT = 1;
constexpr std::uint16_t HEAD_JOINT = 2;
constexpr double HEAD_HEIGHT = 1.6;
constexpr std::uint32_t HAIR = 1;
constexpr std::uint32_t BROWS = 2;
constexpr int RING_STEPS = 16;
constexpr double LOWEST_HAIR = 1.5;
constexpr double SECTOR_WIDTH = 2.0 * std::numbers::pi / 8.0;

struct Figure {
    Character::Skeleton m_skeleton;
    Character::CharacterMesh m_mesh;
    std::vector<std::uint32_t> m_surfaces;
};

void addVertex(Figure& figure, const Common::Vec3d& position, std::uint16_t joint, std::uint32_t surface) {
    Character::MeshVertex vertex;
    vertex.m_position = {
        static_cast<float>(position.x), static_cast<float>(position.y), static_cast<float>(position.z)};
    vertex.m_joints = {joint, 0, 0, 0};
    vertex.m_weights = {1.0f, 0.0f, 0.0f, 0.0f};
    figure.m_mesh.m_vertices.push_back(vertex);
    figure.m_surfaces.push_back(surface);
}

Common::Vec3d around(double angle, double radius, double height) {
    return Common::Vec3d{radius * std::sin(angle), height, radius * std::cos(angle)};
}

Figure figure(double hairRadius, double skullCentre) {
    Figure result;
    result.m_skeleton.m_names = {"root", "neck", "head"};
    result.m_skeleton.m_parents = {-1, 0, 1};
    for (const double height : {0.0, 1.5, HEAD_HEIGHT}) {
        result.m_skeleton.m_restPoses.push_back(
            Common::RigidTransform{.rotation = Common::Mat3d{}, .translation = Common::Vec3d{0.0, height, 0.0}});
    }
    result.m_skeleton.m_joints = {ROOT, NECK, HEAD};
    for (int ring = -4; ring <= 4; ++ring) {
        for (int step = 0; step < RING_STEPS; ++step) {
            const double latitude = ring * std::numbers::pi / 9.0;
            const double angle = step * 2.0 * std::numbers::pi / RING_STEPS;
            addVertex(
                result,
                Common::Vec3d{0.0, skullCentre, 0.0} +
                    around(angle, 0.09 * std::cos(latitude), 0.09 * std::sin(latitude)),
                HEAD_JOINT,
                SKIN_SURFACE);
        }
    }
    for (int level = 0; level <= 5; ++level) {
        for (int step = 0; step < RING_STEPS; ++step) {
            addVertex(
                result,
                around(step * 2.0 * std::numbers::pi / RING_STEPS, 0.05, 1.45 + 0.025 * level),
                NECK_JOINT,
                SKIN_SURFACE);
        }
    }
    for (int level = 0; level <= 5; ++level) {
        for (int step = 0; step < RING_STEPS; ++step) {
            addVertex(
                result, around(step * 2.0 * std::numbers::pi / RING_STEPS, 0.15, 1.2 + 0.05 * level), 0, SKIN_SURFACE);
        }
    }
    for (int level = 0; level <= 10; ++level) {
        for (int step = 0; step < RING_STEPS; ++step) {
            const double angle = -std::numbers::pi + step * 2.0 * std::numbers::pi / RING_STEPS;
            addVertex(result, around(angle, hairRadius, 1.75 - 0.025 * level), HEAD_JOINT, HAIR);
        }
    }
    for (int step = 0; step < RING_STEPS; ++step) {
        addVertex(result, around(step * 0.1, 0.1, HEAD_HEIGHT - 0.01), HEAD_JOINT, BROWS);
    }
    return result;
}

SwayRig sway(Figure& subject, std::uint32_t surface = HAIR) {
    const std::vector<SwaySurface> surfaces{SwaySurface{.m_surface = surface, .m_name = "hair", .m_stiffness = 0.3f}};
    return addSwayChains(subject.m_skeleton, subject.m_mesh, subject.m_surfaces, surfaces);
}

Common::Vec3d positionOf(const Character::MeshVertex& vertex) {
    return Common::Vec3d{vertex.m_position[0], vertex.m_position[1], vertex.m_position[2]};
}

float weightOn(
    const Character::Skeleton& skeleton,
    const Character::MeshVertex& vertex,
    std::uint32_t first,
    std::uint32_t end) {
    float total = 0.0f;
    for (std::size_t influence = 0; influence < vertex.m_joints.size(); ++influence) {
        const std::uint32_t bone = skeleton.m_joints[vertex.m_joints[influence]];
        if (bone >= first && bone < end) {
            total += vertex.m_weights[influence];
        }
    }
    return total;
}

std::size_t hairVertex(const Figure& subject, double angle, double height) {
    for (std::size_t vertex = 0; vertex < subject.m_mesh.m_vertices.size(); ++vertex) {
        const Common::Vec3d position = positionOf(subject.m_mesh.m_vertices[vertex]);
        const double turn = std::remainder(std::atan2(position.x, position.z) - angle, 2.0 * std::numbers::pi);
        if (subject.m_surfaces[vertex] == HAIR && std::abs(position.y - height) < 1e-4 && std::abs(turn) < 1e-4) {
            return vertex;
        }
    }
    ADD_FAILURE() << "no hair vertex at " << angle << ", " << height;
    return 0;
}

double distanceToCollider(const Figure& subject, const SwayCollider& collider, const Common::Vec3d& point) {
    const Common::RigidTransform& rest = subject.m_skeleton.m_restPoses[collider.m_bone];
    const Common::Vec3d start = Common::transformPoint(rest, collider.m_start);
    const Common::Vec3d end = Common::transformPoint(rest, collider.m_end);
    const Common::Vec3d span = end - start;
    const double squared = Common::dot(span, span);
    const double along = squared > 0.0 ? std::clamp(Common::dot(point - start, span) / squared, 0.0, 1.0) : 0.0;
    return Common::length(point - (start + along * span));
}

TEST(SwayChainsTest, HangsAChainForEachSectorFromTheFollowedJointDownToTheLowestVertex) {
    Figure subject = figure(0.12, 1.68);
    const SwayRig rig = sway(subject);
    ASSERT_EQ(rig.m_chains.size(), 8u);
    for (const SwayChain& chain : rig.m_chains) {
        EXPECT_EQ(chain.m_bones, 4u);
        EXPECT_FLOAT_EQ(chain.m_stiffness, 0.3f);
        EXPECT_EQ(subject.m_skeleton.m_parents[chain.m_root], static_cast<std::int32_t>(HEAD));
        EXPECT_NEAR(subject.m_skeleton.m_restPoses[chain.m_root].translation.y, HEAD_HEIGHT, 1e-9);
        for (std::uint32_t bone = chain.m_root + 1; bone < chain.m_root + chain.m_bones; ++bone) {
            EXPECT_EQ(subject.m_skeleton.m_parents[bone], static_cast<std::int32_t>(bone - 1));
            EXPECT_LT(
                subject.m_skeleton.m_restPoses[bone].translation.y,
                subject.m_skeleton.m_restPoses[bone - 1].translation.y);
        }
        EXPECT_NEAR(subject.m_skeleton.m_restPoses[chain.m_root + chain.m_bones - 1].translation.y, LOWEST_HAIR, 1e-9);
    }
    EXPECT_EQ(subject.m_skeleton.m_names[rig.m_chains[0].m_root], "hair_sway0_0");
    EXPECT_EQ(subject.m_skeleton.m_names.size(), 3u + 8u * 4u);
    EXPECT_EQ(subject.m_skeleton.m_restPoses.size(), subject.m_skeleton.m_names.size());
    EXPECT_EQ(subject.m_skeleton.m_joints.size(), 3u + 8u * 4u);
}

TEST(SwayChainsTest, CutsALongDropIntoAtMostSixLinksOfAboutFourCentimetres) {
    Figure subject = figure(0.12, 1.68);
    for (Character::MeshVertex& vertex : subject.m_mesh.m_vertices) {
        if (vertex.m_position[1] < 1.52f && vertex.m_position[1] > 1.48f && vertex.m_joints[0] == HEAD_JOINT) {
            vertex.m_position[1] = 1.0f;
        }
    }
    const SwayRig rig = sway(subject);
    ASSERT_FALSE(rig.m_chains.empty());
    EXPECT_EQ(rig.m_chains[0].m_bones, 7u);
    for (std::uint32_t bone = rig.m_chains[0].m_root; bone < rig.m_chains[0].m_root + 7; ++bone) {
        EXPECT_LT(subject.m_skeleton.m_restPoses[bone].translation.z, -0.1) << "bone " << bone;
    }
}

TEST(SwayChainsTest, GivesADropOfSeventeenCentimetresFiveLinks) {
    Figure subject = figure(0.12, 1.68);
    for (Character::MeshVertex& vertex : subject.m_mesh.m_vertices) {
        if (vertex.m_position[1] < 1.52f && vertex.m_position[1] > 1.48f && vertex.m_joints[0] == HEAD_JOINT) {
            vertex.m_position[1] = 1.43f;
        }
    }
    const SwayRig rig = sway(subject);
    ASSERT_FALSE(rig.m_chains.empty());
    EXPECT_EQ(rig.m_chains[0].m_bones, 6u);
}

TEST(SwayChainsTest, RunsEachChainThroughTheMiddleOfItsSector) {
    Figure subject = figure(0.12, 1.68);
    const std::size_t strand = hairVertex(subject, -std::numbers::pi, 1.575);
    subject.m_mesh.m_vertices[strand].m_position[0] = 0.03f;
    const SwayRig rig = sway(subject);
    const std::uint32_t back = rig.m_chains[0].m_root;
    for (std::uint32_t bone = back; bone < back + rig.m_chains[0].m_bones; ++bone) {
        const Common::Vec3d point = subject.m_skeleton.m_restPoses[bone].translation;
        if (bone == back + 1) {
            EXPECT_GT(point.x, 0.0);
        } else {
            EXPECT_NEAR(point.x, 0.0, 1e-9) << "bone " << bone;
        }
        EXPECT_LT(point.z, -0.1);
    }
    const std::uint32_t side = rig.m_chains[2].m_root;
    EXPECT_LT(subject.m_skeleton.m_restPoses[side + 1].translation.x, -0.1);
}

TEST(SwayChainsTest, GivesNoChainsToASurfaceThatHangsLessThanTwoCentimetres) {
    Figure subject = figure(0.12, 1.68);
    const Figure before = subject;
    const SwayRig rig = sway(subject, BROWS);
    EXPECT_TRUE(rig.m_chains.empty());
    EXPECT_TRUE(rig.m_colliders.empty());
    EXPECT_EQ(subject.m_skeleton.m_names.size(), before.m_skeleton.m_names.size());
    for (std::size_t vertex = 0; vertex < subject.m_mesh.m_vertices.size(); ++vertex) {
        EXPECT_EQ(subject.m_mesh.m_vertices[vertex].m_joints, before.m_mesh.m_vertices[vertex].m_joints);
    }
}

TEST(SwayChainsTest, MovesOnlyTheHangingVerticesOfTheSwayingSurfaceOntoTheChains) {
    Figure subject = figure(0.12, 1.68);
    subject.m_mesh.m_vertices[hairVertex(subject, -std::numbers::pi, 1.625)].m_position[1] = 1.61f;
    const Figure before = subject;
    const SwayRig rig = sway(subject);
    const std::uint32_t firstChainBone = rig.m_chains.front().m_root;
    const auto end = static_cast<std::uint32_t>(subject.m_skeleton.m_names.size());
    for (std::size_t vertex = 0; vertex < subject.m_mesh.m_vertices.size(); ++vertex) {
        const Character::MeshVertex& moved = subject.m_mesh.m_vertices[vertex];
        const bool hangs = subject.m_surfaces[vertex] == HAIR && moved.m_position[1] < HEAD_HEIGHT;
        if (!hangs) {
            EXPECT_EQ(moved.m_joints, before.m_mesh.m_vertices[vertex].m_joints) << vertex;
            EXPECT_EQ(moved.m_weights, before.m_mesh.m_vertices[vertex].m_weights) << vertex;
        } else {
            EXPECT_GT(weightOn(subject.m_skeleton, moved, firstChainBone, end), 0.0f) << vertex;
        }
    }
}

TEST(SwayChainsTest, FadesFromTheVertexsOwnWeightsToTheChainsOverTheFirstTwoCentimetres) {
    Figure subject = figure(0.12, 1.68);
    const std::size_t near = hairVertex(subject, -std::numbers::pi, 1.575);
    subject.m_mesh.m_vertices[near].m_position[1] = static_cast<float>(HEAD_HEIGHT - 0.01);
    const SwayRig rig = sway(subject);
    const std::uint32_t back = rig.m_chains[0].m_root;
    const Character::MeshVertex& faded = subject.m_mesh.m_vertices[near];
    EXPECT_NEAR(weightOn(subject.m_skeleton, faded, back, back + rig.m_chains[0].m_bones), 0.5f, 1e-3f);
    EXPECT_NEAR(weightOn(subject.m_skeleton, faded, HEAD, HEAD + 1), 0.5f, 1e-3f);
    const Character::MeshVertex& lowest =
        subject.m_mesh.m_vertices[hairVertex(subject, -std::numbers::pi, LOWEST_HAIR)];
    ASSERT_NEAR(lowest.m_weights[0], 1.0f, 1e-5f);
    EXPECT_EQ(subject.m_skeleton.m_joints[lowest.m_joints[0]], back + rig.m_chains[0].m_bones - 1);
}

TEST(SwayChainsTest, SharesAVertexBetweenTheTwoBonesOfItsLinkByHeight) {
    Figure subject = figure(0.12, 1.68);
    const SwayRig rig = sway(subject);
    const std::uint32_t back = rig.m_chains[0].m_root;
    const double link = (HEAD_HEIGHT - LOWEST_HAIR) / 3.0;
    const Character::MeshVertex& vertex = subject.m_mesh.m_vertices[hairVertex(subject, -std::numbers::pi, 1.55)];
    const double along = (HEAD_HEIGHT - 1.55) / link - 1.0;
    EXPECT_NEAR(weightOn(subject.m_skeleton, vertex, back + 1, back + 2), 1.0 - along, 1e-3);
    EXPECT_NEAR(weightOn(subject.m_skeleton, vertex, back + 2, back + 3), along, 1e-3);
}

TEST(SwayChainsTest, SharesAVertexBetweenTheChainsOfTheTwoSectorsAroundIt) {
    Figure subject = figure(0.12, 1.68);
    const SwayRig rig = sway(subject);
    const Character::MeshVertex& vertex =
        subject.m_mesh.m_vertices[hairVertex(subject, -std::numbers::pi + SECTOR_WIDTH / 2.0, 1.55)];
    const SwayChain& first = rig.m_chains[0];
    const SwayChain& second = rig.m_chains[1];
    EXPECT_NEAR(weightOn(subject.m_skeleton, vertex, first.m_root, first.m_root + first.m_bones), 0.5f, 1e-3f);
    EXPECT_NEAR(weightOn(subject.m_skeleton, vertex, second.m_root, second.m_root + second.m_bones), 0.5f, 1e-3f);
}

TEST(SwayChainsTest, LeavesTheShareOfASectorWithoutAChainWithTheVertexsOwnWeights) {
    Figure subject = figure(0.12, 1.68);
    for (std::size_t vertex = 0; vertex < subject.m_mesh.m_vertices.size(); ++vertex) {
        Character::MeshVertex& meshVertex = subject.m_mesh.m_vertices[vertex];
        const double angle = std::atan2(meshVertex.m_position[0], meshVertex.m_position[2]);
        if (subject.m_surfaces[vertex] == HAIR && std::abs(std::abs(angle) - std::numbers::pi) > 1e-6 &&
            meshVertex.m_position[1] < HEAD_HEIGHT) {
            meshVertex.m_position[1] = static_cast<float>(HEAD_HEIGHT + 0.01);
        }
    }
    addVertex(subject, around(-std::numbers::pi + SECTOR_WIDTH / 4.0, 0.12, 1.55), HEAD_JOINT, HAIR);
    const SwayRig rig = sway(subject);
    ASSERT_EQ(rig.m_chains.size(), 1u);
    const Character::MeshVertex& vertex = subject.m_mesh.m_vertices.back();
    const SwayChain& back = rig.m_chains[0];
    EXPECT_NEAR(weightOn(subject.m_skeleton, vertex, back.m_root, back.m_root + back.m_bones), 0.75f, 1e-3f);
    EXPECT_NEAR(weightOn(subject.m_skeleton, vertex, HEAD, HEAD + 1), 0.25f, 1e-3f);
}

TEST(SwayChainsTest, KeepsTheChainsOffTheHeadNeckAndChestWithABallAndCapsules) {
    Figure subject = figure(0.12, 1.68);
    const SwayRig rig = sway(subject);
    ASSERT_EQ(rig.m_colliders.size(), 3u);
    const SwayCollider& head = rig.m_colliders[0];
    EXPECT_EQ(head.m_bone, HEAD);
    EXPECT_EQ(head.m_start, head.m_end);
    EXPECT_NEAR(head.m_start.y, 1.68 - HEAD_HEIGHT, 1e-6);
    EXPECT_NEAR(head.m_radius, 0.09, 1e-6);
    const SwayCollider& neck = rig.m_colliders[1];
    EXPECT_EQ(neck.m_bone, NECK);
    EXPECT_NEAR(Common::length(neck.m_start), 0.0, 1e-9);
    EXPECT_NEAR(neck.m_end.y, HEAD_HEIGHT - 1.5, 1e-9);
    EXPECT_NEAR(neck.m_radius, 0.05, 1e-6);
    const SwayCollider& chest = rig.m_colliders[2];
    EXPECT_EQ(chest.m_bone, ROOT);
    EXPECT_NEAR(chest.m_end.y, 1.5, 1e-9);
    double nearest = 1.0;
    for (const SwayChain& chain : rig.m_chains) {
        for (std::uint32_t bone = chain.m_root + 1; bone < chain.m_root + chain.m_bones; ++bone) {
            nearest =
                std::min(nearest, distanceToCollider(subject, chest, subject.m_skeleton.m_restPoses[bone].translation));
        }
    }
    EXPECT_LT(chest.m_radius, 0.15 - 1e-3);
    EXPECT_NEAR(chest.m_radius, 0.9 * nearest, 1e-6);
}

TEST(SwayChainsTest, ShrinksAColliderUntilEveryChainBoneBelowARootIsClearOfIt) {
    Figure subject = figure(0.08, HEAD_HEIGHT);
    const SwayRig rig = sway(subject);
    ASSERT_FALSE(rig.m_colliders.empty());
    const SwayCollider& head = rig.m_colliders[0];
    ASSERT_EQ(head.m_bone, HEAD);
    double nearest = 1.0;
    for (const SwayChain& chain : rig.m_chains) {
        for (std::uint32_t bone = chain.m_root + 1; bone < chain.m_root + chain.m_bones; ++bone) {
            nearest =
                std::min(nearest, distanceToCollider(subject, head, subject.m_skeleton.m_restPoses[bone].translation));
        }
    }
    EXPECT_LT(head.m_radius, 0.09 - 1e-3);
    EXPECT_NEAR(head.m_radius, 0.9 * nearest, 1e-6);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
