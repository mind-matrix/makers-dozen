#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Garment.h"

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

TEST(GarmentTest, RefusesAnotherCage) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("garments/tee.mdca"));
    ASSERT_NE(file, nullptr);

    EXPECT_EQ(Garment::create(*file, 8, 8), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
