#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/HeadSpace.h"
#include "MakersDozen/Creator/ScalpDistance.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float RADIUS = 0.1f;

/// A ball that is `m_wrong` larger than it says on the side where x is positive, and unknown far from its middle.
class RoughBall final : public SkinDistanceInterface {
public:
    explicit RoughBall(float wrong) : m_wrong(wrong) {
    }

    [[nodiscard]] SurfaceDistance at(const Vec3& point) const override {
        const float far = length(point);
        const float radius = point.x > 0.0f ? RADIUS - m_wrong : RADIUS;
        return {.m_distance = far > 0.3f ? FAR_AWAY : far - radius, .m_outward = point};
    }

private:
    float m_wrong;
};

/// Places all over the upper half of the ball.
[[nodiscard]] std::vector<Vec3> upperHalf() {
    std::vector<Vec3> places;
    for (float rise = 0.0f; rise <= 1.57f; rise += 0.03f) {
        for (float turn = 0.0f; turn < 6.28f; turn += 0.03f) {
            const Vec3 way{std::cos(rise) * std::sin(turn), std::sin(rise), std::cos(rise) * std::cos(turn)};
            places.push_back(way * RADIUS);
        }
    }
    return places;
}

TEST(ScalpDistanceTest, IsRightByTheSkinThoughWhatItUsesIsNot) {
    const RoughBall ball(0.004f);
    const std::vector<Vec3> places = upperHalf();
    const ScalpDistance scalp(ball, places, {});

    ASSERT_NEAR(ball.at({0.1f, 0.0f, 0.0f}).m_distance, 0.004f, 1.0e-5f);
    EXPECT_NEAR(scalp.at({0.12f, 0.02f, 0.0f}).m_distance, std::hypot(0.12f, 0.02f) - RADIUS, 1.0e-4f);
    EXPECT_NEAR(scalp.at({-0.12f, 0.02f, 0.0f}).m_distance, std::hypot(0.12f, 0.02f) - RADIUS, 1.0e-4f);
}

TEST(ScalpDistanceTest, GivesWhatItUsesFarFromTheSkin) {
    const RoughBall ball(0.004f);
    const std::vector<Vec3> places = upperHalf();
    const ScalpDistance scalp(ball, places, {});

    EXPECT_EQ(scalp.at({0.02f, -0.12f, 0.0f}).m_distance, ball.at({0.02f, -0.12f, 0.0f}).m_distance);
    EXPECT_EQ(scalp.at({0.0f, 1.0f, 0.0f}).m_distance, FAR_AWAY);
}

TEST(ScalpDistanceTest, FindsNoRootOfAnyoneFarOverTheSkin) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("hair/head.mdca"));
    ASSERT_NE(file, nullptr);
    const std::unique_ptr<HeadSpace> head = HeadSpace::create(*file, Testing::bodySpace().surface().surfaceSize());
    const std::unique_ptr<Follicles> follicles =
        Follicles::create(Testing::bodyFile(), Testing::bodySpace().surface().surfaceSize());
    ASSERT_TRUE(head != nullptr && follicles != nullptr);
    for (const CharacterRecipe& recipe :
         {CharacterRecipe{},
          CharacterRecipe{.m_gender = 1.0f, .m_ageYears = 24.0f, .m_heightCentimetres = 163.0f, .m_asian = 1.0f},
          CharacterRecipe{.m_ageYears = 82.0f, .m_heightCentimetres = 198.0f, .m_weight = 0.1f}}) {
        const BodyShape body = Testing::bodySpace().shape(recipe);
        head->fit(body, recipe.m_heightCentimetres / 172.0f, 0.018f);
        const std::vector<HairRoot> roots = follicles->roots(HairGroup::SCALP, body);
        const ScalpDistance scalp(
            *head, body.m_surface.m_positions, body.m_eyes[0].m_centre - Vec3{0.0f, -0.02f, 0.10f});
        std::size_t off = 0;
        for (const HairRoot& root : roots) {
            off += scalp.at(root.m_position).m_distance > 0.001f ? 1u : 0u;
        }
        EXPECT_LT(off, roots.size() / 50) << recipe.m_heightCentimetres;
    }
}

}  // namespace
}  // namespace MakersDozen::Creator
