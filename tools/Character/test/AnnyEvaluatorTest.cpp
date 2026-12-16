#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyEvaluator.h"
#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Common/ArrayContainer.h"

namespace MakersDozen::Tools::Character {
namespace {

constexpr std::size_t GOLDEN_INPUTS = 11;
constexpr std::size_t AXES = 3;
constexpr std::size_t POSE_SIZE = 16;
constexpr std::size_t POSE_COLUMNS = 4;
constexpr double VERTEX_TOLERANCE_METRES = 1.0e-5;
constexpr double ROTATION_TOLERANCE = 1.0e-4;

class AnnyEvaluatorTest : public ::testing::Test {
protected:
    void SetUp() override {
        auto model = AnnyModel::create(MD_TEST_ANNY_MODEL);
        ASSERT_TRUE(model) << model.error().m_message;
        m_model = std::move(model).value();
        auto golden = Common::ArrayContainer::create(MD_TEST_ANNY_GOLDEN);
        ASSERT_TRUE(golden) << golden.error().m_message;
        m_golden = std::move(golden).value();
    }

    static Phenotype phenotypeOf(const std::vector<double>& inputs, std::size_t row) {
        const double* values = inputs.data() + row * GOLDEN_INPUTS;
        return Phenotype{
            .m_gender = values[0],
            .m_age = values[1],
            .m_muscle = values[2],
            .m_weight = values[3],
            .m_height = values[4],
            .m_proportions = values[5],
            .m_cupsize = values[6],
            .m_firmness = values[7],
            .m_african = values[8],
            .m_asian = values[9],
            .m_caucasian = values[10]};
    }

    std::unique_ptr<AnnyModel> m_model;
    std::unique_ptr<Common::ArrayContainer> m_golden;
};

TEST_F(AnnyEvaluatorTest, RestBodiesMatchAnnyForEveryGoldenPhenotype) {
    const std::vector<std::size_t> shape = m_golden->shape("phenotypes");
    ASSERT_EQ(shape.size(), 2u);
    const std::size_t cases = shape[0];
    const std::size_t vertices = m_model->vertexCount();
    const std::size_t bones = m_model->boneCount();
    const std::vector<std::size_t> inputShape{cases, GOLDEN_INPUTS};
    const std::vector<std::size_t> vertexShape{cases, vertices, AXES};
    const std::vector<std::size_t> poseShape{cases, bones, POSE_COLUMNS, POSE_COLUMNS};
    auto inputs = m_golden->doubles("phenotypes", inputShape);
    auto expectedVertices = m_golden->doubles("restVertices", vertexShape);
    auto expectedPoses = m_golden->doubles("restBonePoses", poseShape);
    ASSERT_TRUE(inputs && expectedVertices && expectedPoses);

    for (std::size_t row = 0; row < cases; ++row) {
        SCOPED_TRACE(row);
        const RestBody body = evaluateRestBody(*m_model, phenotypeOf(inputs.value(), row));
        ASSERT_EQ(body.m_vertices.size(), vertices);
        ASSERT_EQ(body.m_bonePoses.size(), bones);

        double worstVertex = 0.0;
        for (std::size_t v = 0; v < vertices; ++v) {
            const double* expected = expectedVertices.value().data() + (row * vertices + v) * AXES;
            const Common::Vec3d difference = body.m_vertices[v] - Common::Vec3d{expected[0], expected[1], expected[2]};
            worstVertex = std::max(worstVertex, Common::length(difference));
        }
        EXPECT_LT(worstVertex, VERTEX_TOLERANCE_METRES);

        double worstRotation = 0.0;
        double worstHead = 0.0;
        for (std::size_t b = 0; b < bones; ++b) {
            const double* pose = expectedPoses.value().data() + (row * bones + b) * POSE_SIZE;
            const Common::RigidTransform& actual = body.m_bonePoses[b];
            for (std::size_t r = 0; r < AXES; ++r) {
                for (std::size_t c = 0; c < AXES; ++c) {
                    worstRotation =
                        std::max(worstRotation, std::abs(actual.rotation.m[r][c] - pose[r * POSE_COLUMNS + c]));
                }
            }
            const Common::Vec3d head{
                pose[0 * POSE_COLUMNS + 3], pose[1 * POSE_COLUMNS + 3], pose[2 * POSE_COLUMNS + 3]};
            worstHead = std::max(worstHead, Common::length(actual.translation - head));
        }
        EXPECT_LT(worstRotation, ROTATION_TOLERANCE);
        EXPECT_LT(worstHead, VERTEX_TOLERANCE_METRES);
    }
}

TEST_F(AnnyEvaluatorTest, CoefficientsHaveOneValuePerCompactBlendshape) {
    EXPECT_EQ(phenotypeCoefficients(*m_model, Phenotype{}).size(), m_model->blendshapeCount());
}

TEST_F(AnnyEvaluatorTest, ParametersTheModelDoesNotListAreHeldAtTheirDefault) {
    Phenotype changed;
    changed.m_african = 1.0;
    changed.m_asian = 0.0;
    changed.m_caucasian = 0.0;
    changed.m_cupsize = 0.9;
    EXPECT_EQ(phenotypeCoefficients(*m_model, changed), phenotypeCoefficients(*m_model, Phenotype{}));
    EXPECT_EQ(
        ignoredPhenotypes(*m_model, changed), (std::vector<std::string>{"cupsize", "african", "asian", "caucasian"}));
    EXPECT_TRUE(ignoredPhenotypes(*m_model, Phenotype{}).empty());
}

}  // namespace
}  // namespace MakersDozen::Tools::Character
