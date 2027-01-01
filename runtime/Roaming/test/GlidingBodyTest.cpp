#include <gtest/gtest.h>

#include <memory>

#include "GlidingBody.h"
#include "Junk/Core/Vec3.h"
#include "RoamingWorld.h"

namespace MakersDozen::Roaming {
namespace {

using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;

/// Glides `body` for `seconds` with `velocity`.
void go(GlidingBody& body, const Vec3& velocity, float seconds) {
    for (float gone = 0.0f; gone < seconds; gone += FRAME) {
        body.glide(velocity, FRAME);
    }
}

TEST(GlidingBodyTest, GoesAsFarAsItIsTold) {
    const RoamingWorld world;
    const std::unique_ptr<GlidingBody> body = GlidingBody::create(world.physics(), {.m_feet = {1.0f, 0.0f, 2.0f}});
    ASSERT_NE(body, nullptr);

    go(*body, {0.5f, 0.0f, 3.0f}, 1.0f);

    EXPECT_NEAR(body->feet().x, 1.5f, 0.03f);
    EXPECT_NEAR(body->feet().z, 5.0f, 0.06f);
    EXPECT_FLOAT_EQ(body->feet().y, 0.0f);
}

TEST(GlidingBodyTest, IsStoppedByAWall) {
    RoamingWorld world;
    world.addBox({0.0f, 1.0f, 3.0f}, {4.0f, 1.0f, 0.5f});
    const std::unique_ptr<GlidingBody> body = GlidingBody::create(world.physics(), {});
    ASSERT_NE(body, nullptr);

    go(*body, {0.0f, 0.0f, 3.0f}, 2.0f);

    EXPECT_NEAR(body->feet().z, 2.5f - GlidingBodyDesc{}.m_radius, 0.05f);
}

TEST(GlidingBodyTest, SlidesAlongAWall) {
    RoamingWorld world;
    world.addBox({0.0f, 1.0f, 3.0f}, {20.0f, 1.0f, 0.5f});
    const std::unique_ptr<GlidingBody> body = GlidingBody::create(world.physics(), {});
    ASSERT_NE(body, nullptr);

    go(*body, {2.0f, 0.0f, 2.0f}, 3.0f);

    EXPECT_GT(body->feet().x, 5.0f);
    EXPECT_LT(body->feet().z, 2.5f);
}

TEST(GlidingBodyTest, PassesOverWhatItClears) {
    RoamingWorld world;
    world.addBox({0.0f, 0.15f, 3.0f}, {4.0f, 0.15f, 0.5f});
    const std::unique_ptr<GlidingBody> body = GlidingBody::create(world.physics(), {});
    ASSERT_NE(body, nullptr);

    go(*body, {0.0f, 0.0f, 3.0f}, 2.0f);

    EXPECT_NEAR(body->feet().z, 6.0f, 0.06f);
}

TEST(GlidingBodyTest, IsStoppedByWhatIsJustTooHighToClear) {
    for (const float higher : {0.005f, 0.02f, 0.05f, 0.1f}) {
        const float half = 0.5f * (GlidingBodyDesc{}.m_clears + higher);
        RoamingWorld world;
        world.addBox({0.0f, half, 3.0f}, {20.0f, half, 0.5f});
        const std::unique_ptr<GlidingBody> body = GlidingBody::create(world.physics(), {});
        ASSERT_NE(body, nullptr);

        go(*body, {1.0f, 0.0f, 2.0f}, 3.0f);

        EXPECT_LT(body->feet().z, 2.5f) << "higher by " << higher;
        EXPECT_GT(body->feet().x, 2.5f) << "higher by " << higher;
    }
}

TEST(GlidingBodyTest, IsWhereItIsPut) {
    const RoamingWorld world;
    const std::unique_ptr<GlidingBody> body = GlidingBody::create(world.physics(), {});
    ASSERT_NE(body, nullptr);

    body->put({2.0f, 1.5f, -3.0f});
    body->glide({}, FRAME);

    EXPECT_NEAR(length(body->feet() - Vec3{2.0f, 1.5f, -3.0f}), 0.0f, 0.01f);
}

TEST(GlidingBodyTest, HasMeasuresOfAPerson) {
    const RoamingWorld world;
    EXPECT_EQ(GlidingBody::create(world.physics(), {.m_radius = 0.0f}), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Roaming
