#include <gtest/gtest.h>

#include <numbers>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Roaming/FollowCamera.h"
#include "RoamingWorld.h"

namespace MakersDozen::Roaming {
namespace {

using Junk::Core::Vec3;

constexpr float HEIGHT = 1.8f;
constexpr float NEAR = 1.0e-3f;
constexpr float FRAME = 1.0f / 60.0f;

TEST(FollowCameraTest, StandsBehindTheCharacter) {
    const RoamingWorld world;
    FollowCamera camera;
    camera.goBehind(0.0f);
    camera.follow({1.0f, 0.0f, 2.0f}, {}, HEIGHT, -1.0f, world.physics(), {});
    const Vec3 eye = camera.transform().translation;
    EXPECT_NEAR(eye.x, 1.0f, NEAR);
    EXPECT_LT(eye.z, 0.0f);
    EXPECT_GT(eye.y, HEIGHT * 0.7f);
    const Vec3 looks = rotate(camera.transform().rotation, Vec3{0.0f, 0.0f, -1.0f});
    EXPECT_GT(looks.z, 0.8f);
}

TEST(FollowCameraTest, GoesAroundWithoutMovingTheCharacter) {
    const RoamingWorld world;
    FollowCamera camera;
    camera.follow({}, {}, HEIGHT, -1.0f, world.physics(), {});
    camera.orbit(0.5f * std::numbers::pi_v<float>, 0.0f);
    EXPECT_NEAR(camera.heading(), 0.5f * std::numbers::pi_v<float>, NEAR);
    EXPECT_LT(camera.transform().translation.x, -1.0f);
}

TEST(FollowCameraTest, NeverStandsInAWall) {
    RoamingWorld world;
    world.addBox({0.0f, 2.0f, -2.0f}, {5.0f, 2.0f, 0.5f});
    FollowCamera camera;
    camera.follow({}, {}, HEIGHT, -1.0f, world.physics(), {});
    EXPECT_GT(camera.transform().translation.z, -1.5f);
}

TEST(FollowCameraTest, NeverStandsUnderTheGround) {
    const RoamingWorld world;
    FollowCamera camera;
    camera.orbit(0.0f, -5.0f);
    camera.zoom(5.0f);
    camera.follow({}, {}, HEIGHT, -1.0f, world.physics(), {});
    EXPECT_GT(camera.transform().translation.y, 0.0f);
}

TEST(FollowCameraTest, LooksOverTheRightShoulder) {
    const RoamingWorld world;
    FollowCamera camera;
    camera.follow({}, {}, HEIGHT, -1.0f, world.physics(), {});
    const float away = camera.transform().translation.z;
    camera.lookOver(true);
    for (int frame = 0; frame < 60; ++frame) {
        camera.follow({}, {}, HEIGHT, FRAME, world.physics(), {});
    }
    const Vec3 eye = camera.transform().translation;
    EXPECT_LT(eye.x, -0.35f);
    EXPECT_GT(eye.z, 0.5f * away);
    camera.lookOver(false);
    for (int frame = 0; frame < 300; ++frame) {
        camera.follow({}, {}, HEIGHT, FRAME, world.physics(), {});
    }
    EXPECT_NEAR(camera.transform().translation.x, 0.0f, NEAR);
    EXPECT_NEAR(camera.transform().translation.z, away, 0.15f);
}

TEST(FollowCameraTest, LooksAtAPlaceOverTheShoulderUntilThePlayerTurnsIt) {
    const RoamingWorld world;
    const Vec3 place{2.0f, 1.0f, 9.0f};
    FollowCamera camera;
    camera.follow({}, {}, HEIGHT, -1.0f, world.physics(), {});
    camera.lookOver(true, place);
    for (int frame = 0; frame < 90; ++frame) {
        camera.follow({}, {}, HEIGHT, FRAME, world.physics(), {});
    }
    const Junk::Core::Transform eye = camera.transform();
    const Vec3 ahead = rotate(eye.rotation, Vec3{0.0f, 0.0f, -1.0f});
    EXPECT_GT(dot(ahead, normalize(place - eye.translation)), 0.9999f);

    const float before = camera.heading();
    camera.orbit(0.5f, 0.0f);
    camera.follow({}, {}, HEIGHT, FRAME, world.physics(), {});
    EXPECT_NEAR(camera.heading(), before + 0.5f, NEAR);
}

TEST(FollowCameraTest, StaysOutOfAWallBesideTheShoulder) {
    RoamingWorld world;
    world.addBox({-0.7f, 2.0f, 0.0f}, {0.5f, 2.0f, 5.0f});
    FollowCamera camera;
    camera.lookOver(true);
    camera.follow({}, {}, HEIGHT, -1.0f, world.physics(), {});
    EXPECT_GT(camera.transform().translation.x, -0.15f);
}

TEST(FollowCameraTest, ReturnsBehindSomeoneWhoGoesOn) {
    const RoamingWorld world;
    FollowCamera camera;
    camera.follow({}, {}, HEIGHT, -1.0f, world.physics(), {});
    camera.orbit(1.0f, 0.0f);
    const Vec3 velocity{0.0f, 0.0f, 1.4f};
    camera.follow({}, velocity, HEIGHT, FRAME, world.physics(), {});
    EXPECT_NEAR(camera.heading(), 1.0f, NEAR);
    for (int frame = 0; frame < 600; ++frame) {
        camera.follow({}, velocity, HEIGHT, FRAME, world.physics(), {});
    }
    EXPECT_NEAR(camera.heading(), 0.0f, 0.02f);
}

}  // namespace
}  // namespace MakersDozen::Roaming
