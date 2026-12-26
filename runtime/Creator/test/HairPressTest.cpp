#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <vector>

#include "MakersDozen/Creator/HairPress.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float RADIUS = 0.1f;
constexpr float ROOM = 0.01f;

/// A ball around `m_middle`, about which nothing is known further than `m_known` from there.
class Ball final : public SkinDistanceInterface {
public:
    Ball(const Vec3& middle, float radius, float known) : m_middle(middle), m_radius(radius), m_known(known) {
    }

    [[nodiscard]] SurfaceDistance at(const Vec3& point) const override {
        const Vec3 away = point - m_middle;
        return {.m_distance = length(away) > m_known ? FAR_AWAY : length(away) - m_radius, .m_outward = away};
    }

private:
    Vec3 m_middle;
    float m_radius;
    float m_known;
};

[[nodiscard]] std::shared_ptr<const HairPress::Room> room() {
    return std::make_shared<HairPress::Room>(
        HairPress::Room{{}, DirectionMap(std::vector<float>(DirectionMap::CELLS, ROOM))});
}

TEST(HairPressTest, LaysHairFlatUnderWhatIsWorn) {
    std::array points{Vec3{0.0f, 0.16f, 0.0f}, Vec3{0.08f, 0.0f, 0.09f}};

    HairPress(room(), {}).press(points, Ball({}, RADIUS, 1.0f));

    for (const Vec3& point : points) {
        EXPECT_NEAR(length(point), RADIUS + ROOM, 1.0e-4f);
    }
}

TEST(HairPressTest, LeavesHairThatHasRoom) {
    const std::array before{Vec3{0.0f, 0.105f, 0.0f}, Vec3{0.0f, 0.0f, 0.102f}};
    std::array points = before;

    HairPress(room(), {}).press(points, Ball({}, RADIUS, 1.0f));

    EXPECT_EQ(points, before);
}

TEST(HairPressTest, LeavesHairFarFromTheHead) {
    std::array points{Vec3{0.0f, -0.5f, 0.0f}};

    HairPress(room(), {}).press(points, Ball({}, RADIUS, 0.3f));

    EXPECT_EQ(points[0], (Vec3{0.0f, -0.5f, 0.0f}));
}

TEST(HairPressTest, GoesWithTheHead) {
    Transform placed;
    placed.translation = {0.2f, 1.6f, 0.0f};
    placed.scale = {1.2f, 1.2f, 1.2f};
    std::array points{Vec3{0.2f, 1.8f, 0.0f}};

    HairPress(room(), placed).press(points, Ball(placed.translation, RADIUS * 1.2f, 1.0f));

    EXPECT_NEAR(points[0].y, 1.6f + (RADIUS + ROOM) * 1.2f, 1.0e-4f);
}

}  // namespace
}  // namespace MakersDozen::Creator
