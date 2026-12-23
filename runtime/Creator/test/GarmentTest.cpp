#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Garment.h"
#include "MakersDozen/Creator/Soles.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

[[nodiscard]] std::unique_ptr<Garment> load(const std::string& name, const BodyShape& body) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("garments/" + name + ".mdca"));
    return file == nullptr ? nullptr
                           : Garment::create(*file, body.m_cage.size(), Testing::bodySpace().surface().surfaceSize());
}

class EveryGarmentTest : public ::testing::TestWithParam<const char*> {};

TEST_P(EveryGarmentTest, FitsSlimAndHeavyBodies) {
    for (const float weight : {0.1f, 0.9f}) {
        const BodyShape body = Testing::bodySpace().shape({.m_weight = weight});
        const std::unique_ptr<Garment> garment = load(GetParam(), body);
        ASSERT_NE(garment, nullptr);

        const SurfaceShape shape = garment->shape(body, {});

        ASSERT_EQ(shape.m_positions.size(), garment->surface().surfaceSize());
        for (const Vec3& point : shape.m_positions) {
            ASSERT_TRUE(std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z));
            ASSERT_GT(point.y, -0.06f);
            ASSERT_LT(point.y, body.m_height);
        }
    }
}

TEST_P(EveryGarmentTest, HidesSkin) {
    const std::unique_ptr<Garment> garment = load(GetParam(), Testing::bodySpace().shape({}));
    ASSERT_NE(garment, nullptr);
    std::size_t hidden = 0;
    for (std::size_t vertex = 0; vertex < Testing::bodySpace().surface().surfaceSize(); ++vertex) {
        hidden += garment->covers(vertex) ? 1u : 0u;
    }

    EXPECT_GT(hidden, 100u);
}

INSTANTIATE_TEST_SUITE_P(
    Wardrobe,
    EveryGarmentTest,
    ::testing::Values(
        "tee",
        "fitted_tee",
        "crop_top",
        "striped_shirt",
        "blouse",
        "field_jacket",
        "suit_jacket",
        "jeans",
        "slim_jeans",
        "leggings",
        "skirt",
        "denim_shorts",
        "sport_shorts",
        "suit_trousers",
        "leather_shoes",
        "trainers"),
    [](const ::testing::TestParamInfo<const char*>& info) { return std::string(info.param); });

TEST(GarmentTest, KeepsTheSolesOfShoesFlat) {
    const std::optional<std::size_t> left = Testing::bodySpace().findJoint("foot.L");
    const std::optional<std::size_t> right = Testing::bodySpace().findJoint("foot.R");
    ASSERT_TRUE(left.has_value() && right.has_value());
    for (const float weight : {0.0f, 1.0f}) {
        const BodyShape body = Testing::bodySpace().shape({.m_weight = weight});
        const std::unique_ptr<Garment> shoes = load("trainers", body);
        ASSERT_NE(shoes, nullptr);

        const Soles soles = solesOf(shoes->shape(body, {}).m_positions, {body.m_joints[*left], body.m_joints[*right]});

        for (const std::vector<Vec3>& foot : soles.m_points) {
            ASSERT_GT(foot.size(), 8u);
            EXPECT_NEAR(foot[2].y, foot[7].y, 0.0025f) << weight;
        }
        EXPECT_NEAR(soles.m_points[0][4].y, soles.m_points[1][4].y, 0.001f) << weight;
    }
}

TEST(GarmentTest, KnowsTheBowOfEachShoe) {
    const BodyShape body = Testing::bodySpace().shape({});
    const std::unique_ptr<Garment> shoes = load("trainers", body);
    ASSERT_NE(shoes, nullptr);
    const SurfaceShape shape = shoes->shape(body, {});
    ASSERT_EQ(shoes->loosePieces().size(), shape.m_positions.size());

    std::array<std::size_t, 3> sizes{};
    for (std::size_t vertex = 0; vertex < shape.m_positions.size(); ++vertex) {
        const std::uint8_t piece = shoes->loosePieces()[vertex];
        ASSERT_LT(piece, sizes.size());
        ++sizes[piece];
        EXPECT_TRUE(piece == 0 || (piece == 1) == (shape.m_positions[vertex].x > 0.0f));
    }

    EXPECT_GT(sizes[1], 0u);
    EXPECT_EQ(sizes[1], sizes[2]);
}

TEST(GarmentTest, KeepsTheTeethBehindTheLips) {
    for (const float weight : {0.0f, 1.0f}) {
        for (const float gender : {0.0f, 1.0f}) {
            const BodyShape body = Testing::bodySpace().shape({.m_gender = gender, .m_weight = weight});
            const std::unique_ptr<Garment> teeth = load("teeth", body);
            ASSERT_NE(teeth, nullptr);

            const SurfaceShape shape = teeth->shape(body, {});
            const Vec3 front = *std::ranges::max_element(shape.m_positions, {}, &Vec3::z);
            float lips = 0.0f;
            for (const Vec3& point : body.m_surface.m_positions) {
                if (std::abs(point.x) < 0.02f && std::abs(point.y - front.y) < 0.012f) {
                    lips = std::max(lips, point.z);
                }
            }

            EXPECT_LT(front.z, lips - 0.002f) << weight << " " << gender;
            EXPECT_GT(front.z, lips - 0.025f) << weight << " " << gender;
        }
    }
}

TEST(GarmentTest, RefusesAnotherCage) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("garments/tee.mdca"));
    ASSERT_NE(file, nullptr);

    EXPECT_EQ(Garment::create(*file, 8, 8), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
