#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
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
constexpr int STEPS = 32;
constexpr double SKIN_RADIUS = 0.08;
constexpr double HAIR_RADIUS = 0.09;
constexpr double HAIR_TOP = 1.8;
constexpr double ROW = 0.005;
constexpr double DEPARTURE = 1.59;

struct Figure {
    Character::Skeleton m_skeleton;
    Character::CharacterMesh m_mesh;
    std::vector<std::uint32_t> m_surfaces;
    std::vector<std::uint32_t> m_hairIndices;
};

std::uint32_t addVertex(Figure& figure, const Common::Vec3d& position, std::uint16_t joint, std::uint32_t surface) {
    Character::MeshVertex vertex;
    vertex.m_position = {
        static_cast<float>(position.x), static_cast<float>(position.y), static_cast<float>(position.z)};
    vertex.m_joints = {joint, 0, 0, 0};
    vertex.m_weights = {1.0f, 0.0f, 0.0f, 0.0f};
    figure.m_mesh.m_vertices.push_back(vertex);
    figure.m_surfaces.push_back(surface);
    return static_cast<std::uint32_t>(figure.m_mesh.m_vertices.size() - 1);
}

Common::Vec3d around(double angle, double radius, double height) {
    return Common::Vec3d{radius * std::sin(angle), height, radius * std::cos(angle)};
}

double angleOf(int step) {
    return -std::numbers::pi + step * 2.0 * std::numbers::pi / STEPS;
}

/// Appends a band of hair around the head through `rows` rings given by `ring(row)` as radius and height, joined into
/// triangles; returns its first vertex.
template <typename Ring>
std::uint32_t addHairBand(Figure& figure, int rows, const Ring& ring, int firstStep = 0, int lastStep = STEPS) {
    const auto first = static_cast<std::uint32_t>(figure.m_mesh.m_vertices.size());
    const int columns = lastStep - firstStep + (lastStep - firstStep == STEPS ? 0 : 1);
    for (int row = 0; row < rows; ++row) {
        const auto [radius, height] = ring(row);
        for (int column = 0; column < columns; ++column) {
            addVertex(figure, around(angleOf(firstStep + column), radius, height), HEAD_JOINT, HAIR);
        }
    }
    const bool closed = lastStep - firstStep == STEPS;
    for (int row = 0; row + 1 < rows; ++row) {
        for (int column = 0; column < (closed ? columns : columns - 1); ++column) {
            const auto a = first + static_cast<std::uint32_t>(row * columns + column);
            const auto b = first + static_cast<std::uint32_t>(row * columns + (column + 1) % columns);
            const auto c = a + static_cast<std::uint32_t>(columns);
            const auto d = b + static_cast<std::uint32_t>(columns);
            figure.m_hairIndices.insert(figure.m_hairIndices.end(), {a, c, d, a, d, b});
        }
    }
    return first;
}

/// A head as an upright cylinder of skin, a neck and a chest, and a sheet of hair around the head one centimetre off
/// it, from its top down to `lowest`, so that the hair rests on the head down to 1.59 m and hangs free below.
Figure figure(double lowest) {
    Figure result;
    result.m_skeleton.m_names = {"root", "neck", "head"};
    result.m_skeleton.m_parents = {-1, 0, 1};
    for (const double height : {0.0, 1.5, HEAD_HEIGHT}) {
        result.m_skeleton.m_restPoses.push_back(
            Common::RigidTransform{.rotation = Common::Mat3d{}, .translation = Common::Vec3d{0.0, height, 0.0}});
    }
    result.m_skeleton.m_joints = {ROOT, NECK, HEAD};
    for (int level = 0; level <= 20; ++level) {
        for (int step = 0; step < STEPS; ++step) {
            addVertex(result, around(angleOf(step), SKIN_RADIUS, HEAD_HEIGHT + 0.01 * level), HEAD_JOINT, SKIN_SURFACE);
        }
    }
    for (int level = 0; level <= 5; ++level) {
        for (int step = 0; step < STEPS; ++step) {
            addVertex(result, around(angleOf(step), 0.05, 1.45 + 0.025 * level), NECK_JOINT, SKIN_SURFACE);
        }
    }
    for (int level = 0; level <= 5; ++level) {
        for (int step = 0; step < STEPS; ++step) {
            addVertex(result, around(angleOf(step), 0.15, 1.2 + 0.05 * level), 0, SKIN_SURFACE);
        }
    }
    const int rows = static_cast<int>(std::lround((HAIR_TOP - lowest) / ROW)) + 1;
    addHairBand(result, rows, [](int row) { return std::pair{HAIR_RADIUS, HAIR_TOP - ROW * row}; });
    for (int step = 0; step < STEPS; ++step) {
        addVertex(result, around(step * 0.1, 0.1, HEAD_HEIGHT - 0.01), HEAD_JOINT, BROWS);
    }
    return result;
}

SwayRig sway(Figure& subject, std::uint32_t guides = 8) {
    const std::vector<SwaySurface> surfaces{SwaySurface{
        .m_surface = HAIR,
        .m_name = "hair",
        .m_stiffness = 0.3f,
        .m_damping = 0.2f,
        .m_gravity = 0.35f,
        .m_drag = 20.0f,
        .m_guides = guides}};
    return addSwayChains(subject.m_skeleton, subject.m_mesh, subject.m_surfaces, subject.m_hairIndices, surfaces);
}

Common::Vec3d positionOf(const Character::MeshVertex& vertex) {
    return Common::Vec3d{vertex.m_position[0], vertex.m_position[1], vertex.m_position[2]};
}

Common::Vec3d restPosition(const Figure& subject, std::uint32_t bone) {
    return subject.m_skeleton.m_restPoses[bone].translation;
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

float weightOnBone(const Character::Skeleton& skeleton, const Character::MeshVertex& vertex, std::uint32_t bone) {
    return weightOn(skeleton, vertex, bone, bone + 1);
}

std::size_t hairVertex(const Figure& subject, double angle, double height, double radius = HAIR_RADIUS) {
    for (std::size_t vertex = 0; vertex < subject.m_mesh.m_vertices.size(); ++vertex) {
        const Common::Vec3d position = positionOf(subject.m_mesh.m_vertices[vertex]);
        const double turn = std::remainder(std::atan2(position.x, position.z) - angle, 2.0 * std::numbers::pi);
        if (subject.m_surfaces[vertex] == HAIR && std::abs(position.y - height) < 1e-4 && std::abs(turn) < 1e-4 &&
            std::abs(std::hypot(position.x, position.z) - radius) < 1e-4) {
            return vertex;
        }
    }
    ADD_FAILURE() << "no hair vertex at " << angle << ", " << height;
    return 0;
}

TEST(SwayChainsTest, HangsAGuideChainForEachGroupFromWhereTheHairLeavesTheBody) {
    Figure subject = figure(1.5);
    const std::size_t bones = subject.m_skeleton.m_names.size();
    const SwayRig rig = sway(subject);
    ASSERT_EQ(rig.m_chains.size(), 8u);
    std::uint32_t expectedRoot = static_cast<std::uint32_t>(bones);
    for (std::size_t index = 0; index < rig.m_chains.size(); ++index) {
        const SwayChain& chain = rig.m_chains[index];
        EXPECT_EQ(chain.m_root, expectedRoot);
        EXPECT_EQ(chain.m_bones, 5u);
        EXPECT_FLOAT_EQ(chain.m_stiffness, 0.3f);
        ASSERT_TRUE(chain.m_damping.has_value());
        EXPECT_FLOAT_EQ(*chain.m_damping, 0.2f);
        ASSERT_TRUE(chain.m_gravity.has_value());
        EXPECT_FLOAT_EQ(*chain.m_gravity, 0.35f);
        ASSERT_TRUE(chain.m_drag.has_value());
        EXPECT_FLOAT_EQ(*chain.m_drag, 20.0f);
        EXPECT_EQ(subject.m_skeleton.m_parents[chain.m_root], static_cast<std::int32_t>(HEAD));
        EXPECT_EQ(subject.m_skeleton.m_names[chain.m_root], "hair_guide" + std::to_string(index) + "_0");
        EXPECT_EQ(subject.m_skeleton.m_names[chain.m_root + 4], "hair_guide" + std::to_string(index) + "_4");
        const Common::Vec3d root = restPosition(subject, chain.m_root);
        EXPECT_NEAR(root.y, DEPARTURE, 1e-6);
        EXPECT_NEAR(std::hypot(root.x, root.z), HAIR_RADIUS, 1e-6);
        for (std::uint32_t link = 1; link < chain.m_bones; ++link) {
            EXPECT_EQ(
                subject.m_skeleton.m_parents[chain.m_root + link], static_cast<std::int32_t>(chain.m_root + link - 1));
        }
        for (std::uint32_t link = 1; link < chain.m_bones; ++link) {
            const Common::Vec3d bone = restPosition(subject, chain.m_root + link);
            EXPECT_NEAR(std::hypot(bone.x, bone.z), HAIR_RADIUS, 1e-6) << link;
            EXPECT_NEAR(std::remainder(bone.y - 1.5, ROW), 0.0, 1e-6) << link;
        }
        for (std::uint32_t link = 1; link < 4; ++link) {
            EXPECT_NEAR(restPosition(subject, chain.m_root + link).y, DEPARTURE - 0.0225 * link, 0.0026) << link;
        }
        EXPECT_NEAR(restPosition(subject, chain.m_root + 4).y, 1.505, 1e-6);
        expectedRoot += chain.m_bones;
    }
    EXPECT_EQ(subject.m_skeleton.m_names.size(), bones + 40);
}

TEST(SwayChainsTest, MakesEveryChainBoneButTheRootsASkinJoint) {
    Figure subject = figure(1.5);
    const std::size_t joints = subject.m_skeleton.m_joints.size();
    const SwayRig rig = sway(subject);
    ASSERT_EQ(subject.m_skeleton.m_joints.size(), joints + 32);
    for (const SwayChain& chain : rig.m_chains) {
        EXPECT_EQ(std::ranges::count(subject.m_skeleton.m_joints, chain.m_root), 0);
        for (std::uint32_t link = 1; link < chain.m_bones; ++link) {
            EXPECT_EQ(std::ranges::count(subject.m_skeleton.m_joints, chain.m_root + link), 1);
        }
    }
}

TEST(SwayChainsTest, CutsHangsIntoFourToSixLinksOfAboutFourCentimetres) {
    for (const auto& [lowest, links] : {std::pair{1.57, 4U}, std::pair{1.38, 6U}, std::pair{1.2, 6U}}) {
        Figure subject = figure(lowest);
        const SwayRig rig = sway(subject, 1);
        ASSERT_EQ(rig.m_chains.size(), 1u) << lowest;
        EXPECT_EQ(rig.m_chains[0].m_bones, links + 1) << lowest;
        const double tip = restPosition(subject, rig.m_chains[0].m_root + links).y;
        const double halfLink = 0.5 * (DEPARTURE - lowest) / links;
        EXPECT_GE(tip, lowest - 1e-6) << lowest;
        EXPECT_LT(tip, lowest + halfLink) << lowest;
    }
    Figure five = figure(1.4);
    const SwayRig rig = sway(five, 1);
    ASSERT_EQ(rig.m_chains.size(), 1u);
    EXPECT_EQ(rig.m_chains[0].m_bones, 6u);
}

TEST(SwayChainsTest, GivesNoChainsToHairThatHangsLessThanOneAndAHalfCentimetres) {
    Figure subject = figure(1.58);
    const std::size_t bones = subject.m_skeleton.m_names.size();
    const std::vector<Character::MeshVertex> before = subject.m_mesh.m_vertices;
    const SwayRig rig = sway(subject);
    EXPECT_TRUE(rig.m_chains.empty());
    EXPECT_TRUE(rig.m_colliders.empty());
    EXPECT_EQ(subject.m_skeleton.m_names.size(), bones);
    for (std::size_t vertex = 0; vertex < before.size(); ++vertex) {
        EXPECT_EQ(subject.m_mesh.m_vertices[vertex].m_weights, before[vertex].m_weights);
    }
}

TEST(SwayChainsTest, HangsNoMoreChainsThanItsGuidesNorThanThereArePlacesTheHairLeavesTheBody) {
    for (const auto& [guides, chains] :
         {std::pair{1U, 1U}, std::pair{5U, 5U}, std::pair{32U, 32U}, std::pair{40U, 32U}}) {
        Figure subject = figure(1.5);
        EXPECT_EQ(sway(subject, guides).m_chains.size(), chains) << guides;
    }
    Figure none = figure(1.5);
    EXPECT_TRUE(sway(none, 0).m_chains.empty());
}

TEST(SwayChainsTest, MovesOnlyTheFreeVerticesOfTheSwayingSurfaceOntoTheChains) {
    Figure subject = figure(1.5);
    const std::vector<Character::MeshVertex> before = subject.m_mesh.m_vertices;
    const std::size_t bones = subject.m_skeleton.m_names.size();
    sway(subject);
    for (std::size_t vertex = 0; vertex < before.size(); ++vertex) {
        const Character::MeshVertex& after = subject.m_mesh.m_vertices[vertex];
        const float onChains = weightOn(subject.m_skeleton, after, static_cast<std::uint32_t>(bones), 1000);
        const double height = before[vertex].m_position[1];
        if (subject.m_surfaces[vertex] == HAIR && height < DEPARTURE - 1e-4) {
            EXPECT_GT(onChains, 0.0f) << height;
        } else {
            EXPECT_EQ(after.m_weights, before[vertex].m_weights) << vertex;
            EXPECT_EQ(after.m_joints, before[vertex].m_joints) << vertex;
        }
        float total = 0.0f;
        for (const float weight : after.m_weights) {
            total += weight;
        }
        EXPECT_NEAR(total, 1.0f, 1e-5f);
    }
}

/// The weight of a vertex on the chain bones past each root, summed over all chains, and the share each chain's root
/// would have had.
float onLinkBones(const Figure& subject, const SwayRig& rig, const Character::MeshVertex& vertex) {
    float total = 0.0f;
    for (const SwayChain& chain : rig.m_chains) {
        total += weightOn(subject.m_skeleton, vertex, chain.m_root + 1, chain.m_root + chain.m_bones);
    }
    return total;
}

TEST(SwayChainsTest, FadesFromTheVertexsOwnWeightsToTheChainsOverItsFirstCentimetreFromTheBody) {
    Figure subject = figure(1.5);
    const SwayRig rig = sway(subject);
    for (const auto& [height, fade] : {std::pair{1.585, 0.5}, std::pair{1.58, 1.0}, std::pair{1.575, 1.0}}) {
        const double hang = DEPARTURE - height;
        const auto along = static_cast<float>(hang / 0.09 * 4.0);
        const Character::MeshVertex& vertex = subject.m_mesh.m_vertices[hairVertex(subject, angleOf(3), height)];
        EXPECT_NEAR(onLinkBones(subject, rig, vertex), static_cast<float>(fade) * along, 1e-4f) << height;
        EXPECT_NEAR(weightOnBone(subject.m_skeleton, vertex, HEAD), 1.0f - static_cast<float>(fade) * along, 1e-4f)
            << height;
    }
}

TEST(SwayChainsTest, SharesAVertexBetweenTheTwoBonesOfItsLinkByItsHang) {
    Figure subject = figure(1.5);
    const SwayRig rig = sway(subject, 1);
    ASSERT_EQ(rig.m_chains.size(), 1u);
    const std::uint32_t root = rig.m_chains[0].m_root;
    const Character::MeshVertex& vertex = subject.m_mesh.m_vertices[hairVertex(subject, angleOf(5), 1.535)];
    const double along = (DEPARTURE - 1.535) / 0.09 * 4.0;
    EXPECT_NEAR(weightOnBone(subject.m_skeleton, vertex, root + 2), 3.0 - along, 1e-4);
    EXPECT_NEAR(weightOnBone(subject.m_skeleton, vertex, root + 3), along - 2.0, 1e-4);
    const Character::MeshVertex& tip = subject.m_mesh.m_vertices[hairVertex(subject, angleOf(5), 1.5)];
    EXPECT_NEAR(weightOnBone(subject.m_skeleton, tip, root + 4), 1.0f, 1e-5f);
}

TEST(SwayChainsTest, SharesAVertexBetweenTheTwoGroupsNearestWhereItsHairLeavesTheBody) {
    for (const std::uint32_t guides : {2U, 3U, 5U}) {
        Figure subject = figure(1.5);
        const SwayRig rig = sway(subject, guides);
        ASSERT_EQ(rig.m_chains.size(), guides);
        for (int step = 0; step < STEPS; ++step) {
            const Character::MeshVertex& vertex = subject.m_mesh.m_vertices[hairVertex(subject, angleOf(step), 1.55)];
            const Common::Vec3d departure = around(angleOf(step), HAIR_RADIUS, DEPARTURE);
            std::vector<std::pair<double, double>> chains;
            for (const SwayChain& chain : rig.m_chains) {
                chains.emplace_back(
                    Common::length(departure - restPosition(subject, chain.m_root)),
                    weightOn(subject.m_skeleton, vertex, chain.m_root + 1, chain.m_root + chain.m_bones));
            }
            std::ranges::sort(chains);
            const double near = chains[0].first;
            const double far = chains[1].first;
            const double total = near * near + far * far;
            EXPECT_NEAR(chains[0].second, total > 0.0 ? far * far / total : 1.0, 1e-4) << guides << " " << step;
            EXPECT_NEAR(chains[1].second, total > 0.0 ? near * near / total : 0.0, 1e-4) << guides << " " << step;
            for (std::size_t other = 2; other < chains.size(); ++other) {
                EXPECT_EQ(chains[other].second, 0.0) << guides << " " << step;
            }
        }
    }
}

TEST(SwayChainsTest, MovesEachGroupToTheMiddleOfTheDeparturesNearestItBeforeHangingItsChain) {
    Figure subject = figure(1.58);
    addHairBand(subject, 17, [](int row) { return std::pair{HAIR_RADIUS, 1.58 - ROW * (row + 1)}; }, 0, 16);
    const std::uint32_t seamTop = static_cast<std::uint32_t>(hairVertex(subject, angleOf(0), 1.58));
    const std::uint32_t bandTop = static_cast<std::uint32_t>(hairVertex(subject, angleOf(0), 1.575));
    for (std::uint32_t column = 0; column < 16; ++column) {
        subject.m_hairIndices.insert(
            subject.m_hairIndices.end(),
            {seamTop + column,
             bandTop + column,
             bandTop + column + 1,
             seamTop + column,
             bandTop + column + 1,
             seamTop + column + 1});
    }
    const SwayRig rig = sway(subject, 2);
    ASSERT_EQ(rig.m_chains.size(), 2u);
    std::vector<double> steps;
    for (const SwayChain& chain : rig.m_chains) {
        const Common::Vec3d root = restPosition(subject, chain.m_root);
        steps.push_back((std::atan2(root.x, root.z) + std::numbers::pi) * STEPS / (2.0 * std::numbers::pi));
    }
    std::ranges::sort(steps);
    EXPECT_NEAR(steps[0], 4.0, 1.01);
    EXPECT_NEAR(steps[1], 12.0, 1.01);
}

TEST(SwayChainsTest, LeavesTheShareOfAGroupWithoutAChainWithTheVertexsOwnWeights) {
    Figure subject = figure(1.58);
    addHairBand(
        subject,
        7,
        [](int row) { return std::pair{HAIR_RADIUS, 1.58 - ROW * (row + 1)}; },
        STEPS / 2 - 2,
        STEPS / 2 + 2);
    const std::uint32_t seamTop = static_cast<std::uint32_t>(hairVertex(subject, angleOf(STEPS / 2 - 2), 1.58));
    const std::uint32_t bandTop = static_cast<std::uint32_t>(hairVertex(subject, angleOf(STEPS / 2 - 2), 1.575));
    for (std::uint32_t column = 0; column < 4; ++column) {
        subject.m_hairIndices.insert(
            subject.m_hairIndices.end(),
            {seamTop + column,
             bandTop + column,
             bandTop + column + 1,
             seamTop + column,
             bandTop + column + 1,
             seamTop + column + 1});
    }
    const SwayRig rig = sway(subject, 2);
    ASSERT_EQ(rig.m_chains.size(), 1u);
    const Character::MeshVertex& longSide = subject.m_mesh.m_vertices[hairVertex(subject, angleOf(STEPS / 2), 1.55)];
    EXPECT_GT(onLinkBones(subject, rig, longSide), 0.0f);
    const Character::MeshVertex& shortSide = subject.m_mesh.m_vertices[hairVertex(subject, angleOf(0), 1.58)];
    const float chain = weightOn(subject.m_skeleton, shortSide, rig.m_chains[0].m_root, 1000);
    EXPECT_LT(chain, 0.5f);
    EXPECT_NEAR(weightOnBone(subject.m_skeleton, shortSide, HEAD) + chain, 1.0f, 1e-5f);
}

TEST(SwayChainsTest, GivesAVertexThatNoWayReachesTheHangOfTheNearestVertexThatOneDoes) {
    Figure subject = figure(1.5);
    const std::uint32_t card = addVertex(subject, around(angleOf(7), HAIR_RADIUS + 0.002, 1.53), HEAD_JOINT, HAIR);
    const SwayRig rig = sway(subject, 1);
    ASSERT_EQ(rig.m_chains.size(), 1u);
    const std::uint32_t root = rig.m_chains[0].m_root;
    const double along = (DEPARTURE - 1.53 + 0.002) / 0.09 * 4.0;
    const Character::MeshVertex& vertex = subject.m_mesh.m_vertices[card];
    EXPECT_NEAR(weightOnBone(subject.m_skeleton, vertex, root + 2), 3.0 - along, 1e-3);
    EXPECT_NEAR(weightOnBone(subject.m_skeleton, vertex, root + 3), along - 2.0, 1e-3);
}

/// A figure whose hair ends at 1.55 m in a pleat that zigzags out and back in each half centimetre down, either sharing
/// its top vertices with the hair above or having its own there.
Figure pleated(bool shared) {
    Figure subject = figure(1.55);
    const auto pleat = [](int row) {
        return std::pair{row % 2 == 0 ? HAIR_RADIUS : HAIR_RADIUS + 0.03, 1.55 - ROW * row};
    };
    if (shared) {
        const std::uint32_t top = static_cast<std::uint32_t>(hairVertex(subject, angleOf(0), 1.55));
        const std::uint32_t first = addHairBand(subject, 7, [&](int row) { return pleat(row + 1); });
        for (std::uint32_t column = 0; column < STEPS; ++column) {
            const std::uint32_t next = (column + 1) % STEPS;
            subject.m_hairIndices.insert(
                subject.m_hairIndices.end(),
                {top + column, first + column, first + next, top + column, first + next, top + next});
        }
    } else {
        addHairBand(subject, 8, pleat);
    }
    return subject;
}

TEST(SwayChainsTest, MeasuresTheHangAlongTheSurfaceCountingVerticesAtOnePositionAsOne) {
    for (const bool shared : {true, false}) {
        Figure subject = pleated(shared);
        const SwayRig rig = sway(subject, 1);
        ASSERT_EQ(rig.m_chains.size(), 1u) << shared;
        EXPECT_EQ(rig.m_chains[0].m_bones, 7u) << shared;
    }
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

TEST(SwayChainsTest, KeepsTheChainsOffTheHeadNeckAndChestWithABallAndCapsules) {
    Figure subject = figure(1.3);
    const SwayRig rig = sway(subject);
    ASSERT_EQ(rig.m_colliders.size(), 3u);
    const SwayCollider& head = rig.m_colliders[0];
    EXPECT_EQ(head.m_bone, HEAD);
    EXPECT_EQ(head.m_start, head.m_end);
    EXPECT_NEAR(head.m_start.y, 1.7 - HEAD_HEIGHT, 1e-6);
    const SwayCollider& neck = rig.m_colliders[1];
    EXPECT_EQ(neck.m_bone, NECK);
    EXPECT_NEAR(Common::length(neck.m_start), 0.0, 1e-9);
    EXPECT_NEAR(neck.m_end.y, HEAD_HEIGHT - 1.5, 1e-9);
    EXPECT_NEAR(neck.m_radius, 0.05, 1e-6);
    const SwayCollider& chest = rig.m_colliders[2];
    EXPECT_EQ(chest.m_bone, ROOT);
    EXPECT_NEAR(chest.m_end.y, 1.5, 1e-9);
    for (const SwayCollider& collider : rig.m_colliders) {
        double nearest = 1.0;
        for (const SwayChain& chain : rig.m_chains) {
            for (std::uint32_t bone = chain.m_root + 1; bone < chain.m_root + chain.m_bones; ++bone) {
                nearest = std::min(nearest, distanceToCollider(subject, collider, restPosition(subject, bone)));
            }
        }
        EXPECT_LE(collider.m_radius, 0.9 * nearest + 1e-9);
    }
    double nearestToChest = 1.0;
    for (const SwayChain& chain : rig.m_chains) {
        for (std::uint32_t bone = chain.m_root + 1; bone < chain.m_root + chain.m_bones; ++bone) {
            nearestToChest = std::min(nearestToChest, distanceToCollider(subject, chest, restPosition(subject, bone)));
        }
    }
    EXPECT_LT(chest.m_radius, 0.15 - 1e-3);
    EXPECT_NEAR(chest.m_radius, 0.9 * nearestToChest, 1e-6);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
