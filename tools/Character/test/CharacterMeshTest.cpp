#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"

namespace MakersDozen::Tools::Character {
namespace {

constexpr float WEIGHT_TOLERANCE = 1.0e-6f;
constexpr double POSITION_TOLERANCE = 1.0e-12;

using Common::RigidTransform;
using Common::Vec3d;

TEST(CharacterMeshTest, StrongestInfluencesMergesRepeatsKeepsTheLargestFourAndRenormalizes) {
    const std::vector<std::pair<std::uint32_t, float>> influences{
        {3, 0.25f}, {1, 0.375f}, {3, 0.25f}, {5, 0.0625f}, {7, 0.125f}, {2, 0.1875f}, {9, -0.5f}};
    const auto [joints, weights] = strongestInfluences(influences, 0);
    EXPECT_EQ(joints, (std::array<std::uint16_t, MAX_INFLUENCES>{3, 1, 2, 7}));
    const float kept = 0.5f + 0.375f + 0.1875f + 0.125f;
    EXPECT_NEAR(weights[0], 0.5f / kept, WEIGHT_TOLERANCE);
    EXPECT_NEAR(weights[1], 0.375f / kept, WEIGHT_TOLERANCE);
    EXPECT_NEAR(weights[2], 0.1875f / kept, WEIGHT_TOLERANCE);
    EXPECT_NEAR(weights[3], 0.125f / kept, WEIGHT_TOLERANCE);
}

TEST(CharacterMeshTest, StrongestInfluencesFallsBackWhenNoWeightIsPositive) {
    const std::vector<std::pair<std::uint32_t, float>> influences{{4, 0.0f}, {6, -1.0f}};
    const auto [joints, weights] = strongestInfluences(influences, 11);
    EXPECT_EQ(joints, (std::array<std::uint16_t, MAX_INFLUENCES>{11, 0, 0, 0}));
    EXPECT_EQ(weights, (std::array<float, MAX_INFLUENCES>{1.0f, 0.0f, 0.0f, 0.0f}));
}

TEST(CharacterMeshTest, GltfFrameTurnsZUpIntoYUpAndStandsTheBodyOnTheGround) {
    RestBody body;
    body.m_vertices = {Vec3d{0.0, 0.0, -0.8}, Vec3d{0.25, -1.0, 0.9}};
    body.m_bonePoses = {RigidTransform{Common::Mat3d{}, Vec3d{0.0, 0.0, 0.05}}};
    const RestBody converted = toGltfFrame(body);
    ASSERT_EQ(converted.m_vertices.size(), 2u);
    EXPECT_NEAR(converted.m_vertices[0].y, 0.0, POSITION_TOLERANCE);
    EXPECT_NEAR(converted.m_vertices[1].x, 0.25, POSITION_TOLERANCE);
    EXPECT_NEAR(converted.m_vertices[1].y, 1.7, POSITION_TOLERANCE);
    EXPECT_NEAR(converted.m_vertices[1].z, 1.0, POSITION_TOLERANCE);
    EXPECT_NEAR(converted.m_bonePoses[0].translation.y, 0.85, POSITION_TOLERANCE);
    EXPECT_EQ(converted.m_bonePoses[0].rotation, annyToGltfRotation());
    EXPECT_NEAR(Common::determinant(annyToGltfRotation()), 1.0, POSITION_TOLERANCE);
}

class BodyMeshTest : public ::testing::Test {
protected:
    void SetUp() override {
        auto model = AnnyModel::create(MD_TEST_ANNY_MODEL);
        ASSERT_TRUE(model) << model.error().m_message;
        m_model = std::move(model).value();
        auto reduction = reduceRig(m_model->boneLabels(), m_model->boneParents(), RigProfile::STANDARD);
        ASSERT_TRUE(reduction);
        m_reduction = std::move(reduction).value();
        m_body = toGltfFrame(evaluateRestBody(*m_model, Phenotype{}));
        m_mesh = buildBodyMesh(*m_model, m_body, m_reduction);
    }

    std::unique_ptr<AnnyModel> m_model;
    RigReduction m_reduction;
    RestBody m_body;
    CharacterMesh m_mesh;
};

TEST_F(BodyMeshTest, SplitsVerticesOnlyWhereTextureCoordinatesDiffer) {
    std::set<std::pair<std::uint32_t, std::uint32_t>> pairs;
    for (std::size_t corner = 0; corner < m_model->faces().size(); ++corner) {
        pairs.emplace(m_model->faces()[corner], m_model->faceTextureCoordinates()[corner]);
    }
    EXPECT_EQ(m_mesh.m_vertices.size(), pairs.size());
    EXPECT_EQ(m_mesh.m_indices.size(), m_model->faces().size());
    const std::size_t corner = 0;
    const MeshVertex& first = m_mesh.m_vertices[m_mesh.m_indices[corner]];
    const std::uint32_t uv = m_model->faceTextureCoordinates()[corner];
    EXPECT_EQ(first.m_sourceVertex, m_model->faces()[corner]);
    EXPECT_FLOAT_EQ(first.m_uv[0], m_model->textureCoordinates()[uv * 2]);
    EXPECT_FLOAT_EQ(first.m_uv[1], 1.0f - m_model->textureCoordinates()[uv * 2 + 1]);
}

TEST_F(BodyMeshTest, EveryVertexHasNormalizedWeightsOnSkinJoints) {
    for (const MeshVertex& vertex : m_mesh.m_vertices) {
        float total = 0.0f;
        for (std::size_t i = 0; i < MAX_INFLUENCES; ++i) {
            total += vertex.m_weights[i];
            EXPECT_LT(vertex.m_joints[i], m_reduction.m_joints.size());
        }
        ASSERT_NEAR(total, 1.0f, 1.0e-5f);
        ASSERT_TRUE(std::ranges::is_sorted(vertex.m_weights, std::greater<>()));
    }
}

TEST_F(BodyMeshTest, NormalsAreUnitLengthAndPointOutOfTheTopOfTheHead) {
    const auto top = std::ranges::max_element(
        m_mesh.m_vertices, [](const MeshVertex& a, const MeshVertex& b) { return a.m_position[1] < b.m_position[1]; });
    EXPECT_GT(top->m_normal[1], 0.5f);
    for (const MeshVertex& vertex : m_mesh.m_vertices) {
        const float size = std::hypot(vertex.m_normal[0], vertex.m_normal[1], vertex.m_normal[2]);
        ASSERT_NEAR(size, 1.0f, 1.0e-5f);
    }
}

TEST_F(BodyMeshTest, MeshStandsOnTheGroundAndFacesForward) {
    float lowest = m_mesh.m_vertices.front().m_position[1];
    float highest = lowest;
    for (const MeshVertex& vertex : m_mesh.m_vertices) {
        lowest = std::min(lowest, vertex.m_position[1]);
        highest = std::max(highest, vertex.m_position[1]);
    }
    EXPECT_NEAR(lowest, 0.0f, 1.0e-6f);
    EXPECT_GT(highest, 1.4f);
    EXPECT_LT(highest, 2.1f);

    const auto nose = std::ranges::find(m_model->boneLabels(), std::string("head"));
    ASSERT_NE(nose, m_model->boneLabels().end());
    const auto toe = std::ranges::find(m_model->boneLabels(), std::string("toe1-1.L"));
    const auto foot = std::ranges::find(m_model->boneLabels(), std::string("foot.L"));
    ASSERT_NE(toe, m_model->boneLabels().end());
    ASSERT_NE(foot, m_model->boneLabels().end());
    const auto index = [this](auto it) { return static_cast<std::size_t>(it - m_model->boneLabels().begin()); };
    EXPECT_GT(m_body.m_bonePoses[index(toe)].translation.z, m_body.m_bonePoses[index(foot)].translation.z);
}

TEST_F(BodyMeshTest, SkeletonKeepsEveryBoneAndTheReducedJoints) {
    const Skeleton skeleton = buildSkeleton(*m_model, m_body, m_reduction);
    EXPECT_EQ(skeleton.m_names.size(), m_model->boneCount());
    EXPECT_EQ(skeleton.m_joints, m_reduction.m_joints);
    EXPECT_EQ(skeleton.m_parents.front(), -1);
}

}  // namespace
}  // namespace MakersDozen::Tools::Character
