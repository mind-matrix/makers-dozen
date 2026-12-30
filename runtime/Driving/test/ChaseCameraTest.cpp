#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

#include "Junk/Core/Quat.h"
#include "MakersDozen/Driving/ChaseCamera.h"

namespace MakersDozen::Driving {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float PI = std::numbers::pi_v<float>;
constexpr float PICTURE = 1.0f / 60.0f;

class ChaseCameraTest : public testing::Test {
protected:
    void follow(const Transform& body, const Vec3& velocity, float seconds) {
        for (float time = 0.0f; time < seconds; time += PICTURE) {
            m_camera.follow(m_frame, body, velocity, PICTURE);
        }
    }

    /// Which way the camera looks.
    [[nodiscard]] Vec3 view() const {
        return rotate(m_camera.transform().rotation, Vec3{0.0f, 0.0f, -1.0f});
    }

    Vehicles::VehicleFrame m_frame = Vehicles::frameOf({});
    ChaseCamera m_camera;
};

TEST_F(ChaseCameraTest, StartsBehindTheVehicle) {
    const Transform body{
        .translation = {10.0f, 0.0f, 20.0f}, .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f * PI)};
    m_camera.follow(m_frame, body, {}, PICTURE);
    const Vec3 eye = m_camera.transform().translation;
    EXPECT_LT(eye.x, 10.0f + m_frame.m_tail);
    EXPECT_NEAR(eye.z, 20.0f, 0.01f);
    EXPECT_GT(eye.y, m_frame.m_roofHeight);
    EXPECT_GT(view().x, 0.9f);
}

TEST_F(ChaseCameraTest, KeepsItsDistanceAtAnySpeed) {
    m_camera.follow(m_frame, {}, {}, PICTURE);
    const float standing = length(m_camera.transform().translation);
    Transform body{};
    for (int picture = 0; picture < 60; ++picture) {
        body.translation.z += 60.0f * PICTURE;
        m_camera.follow(m_frame, body, {0.0f, 0.0f, 60.0f}, PICTURE);
    }
    EXPECT_NEAR(length(m_camera.transform().translation - body.translation), standing, 0.01f);
}

TEST_F(ChaseCameraTest, SwingsAfterTheVehicle) {
    m_camera.follow(m_frame, {}, {}, PICTURE);
    const Transform turned{.rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f * PI)};
    follow(turned, {}, 0.1f);
    EXPECT_GT(view().x, 0.1f);
    EXPECT_LT(view().x, 0.7f);
    follow(turned, {}, 2.0f);
    EXPECT_GT(view().x, 0.9f);
}

TEST_F(ChaseCameraTest, LooksWhereASlidingVehicleGoes) {
    const Transform sliding{.rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.25f * PI)};
    follow(sliding, {0.0f, 0.0f, 20.0f}, 2.0f);
    EXPECT_NEAR(view().x, 0.0f, 0.02f);
}

TEST_F(ChaseCameraTest, StaysBehindAVehicleInReverse) {
    follow({}, {0.0f, 0.0f, -8.0f}, 2.0f);
    EXPECT_GT(view().z, 0.9f);
}

TEST_F(ChaseCameraTest, ReturnsOnceThePlayerLetsGo) {
    m_camera.follow(m_frame, {}, {}, PICTURE);
    m_camera.orbit(0.5f * PI, 0.0f);
    follow({}, {}, 5.0f);
    EXPECT_GT(view().x, 0.9f);
    follow({}, {0.0f, 0.0f, 20.0f}, 5.0f);
    EXPECT_NEAR(view().x, 0.0f, 0.02f);
}

TEST_F(ChaseCameraTest, StaysWhereThePlayerTurnedItForAMoment) {
    const Vec3 driving{0.0f, 0.0f, 20.0f};
    follow({}, driving, 5.0f);
    for (int turn = 0; turn < 2; ++turn) {
        m_camera.orbit(turn == 0 ? 0.5f * PI : 0.0f, 0.0f);
        follow({}, driving, 1.0f);
        EXPECT_GT(view().x, 0.97f) << turn;
    }
}

TEST_F(ChaseCameraTest, GoesBehindTheVehicleAtOnceWhenAsked) {
    m_camera.follow(m_frame, {}, {}, PICTURE);
    m_camera.orbit(1.0f, 0.5f);
    const Transform turned{.rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f * PI)};
    m_camera.follow(m_frame, turned, {}, -1.0f);
    EXPECT_GT(view().x, 0.95f);
    EXPECT_NEAR(view().z, 0.0f, 0.001f);
}

TEST_F(ChaseCameraTest, NeverTurnsOver) {
    m_camera.follow(m_frame, {}, {}, PICTURE);
    m_camera.orbit(0.0f, 10.0f);
    EXPECT_GT(view().z, 0.0f);
    EXPECT_LT(view().y, -0.9f);
}

TEST_F(ChaseCameraTest, StaysOutOfTheVehicleAndInSightOfIt) {
    m_camera.follow(m_frame, {}, {}, PICTURE);
    m_camera.zoom(0.0001f);
    EXPECT_LT(m_camera.transform().translation.z, m_frame.m_tail);
    m_camera.zoom(1000000.0f);
    const float farthest = length(m_camera.transform().translation);
    EXPECT_LT(farthest, 50.0f);
    m_camera.zoom(0.0f);
    m_camera.zoom(-1.0f);
    EXPECT_FLOAT_EQ(length(m_camera.transform().translation), farthest);
}

TEST_F(ChaseCameraTest, ShowsAllOfAMast) {
    m_frame = Vehicles::frameOf({.m_body = Vehicles::BodyStyle::SAILING_YACHT});
    m_camera.follow(m_frame, {}, {}, PICTURE);
    const Transform stand = m_camera.transform();
    const auto seenAt = [&](const Vec3& point) {
        const Vec3 local = rotate(conjugate(stand.rotation), point - stand.translation);
        return local.y / (-local.z * std::tan(0.5f * m_camera.lens().verticalFovRadians));
    };
    EXPECT_LT(seenAt(m_frame.m_boat.m_mastTop), 0.98f);
    EXPECT_GT(seenAt({0.0f, 0.0f, m_frame.m_tail}), -1.0f);
}

TEST_F(ChaseCameraTest, FollowsAPlaneThatClimbsButNotAHelicopter) {
    const Vec3 climbing{0.0f, 40.0f, 60.0f};
    const Transform up{.translation = {0.0f, 500.0f, 0.0f}};
    m_frame = Vehicles::frameOf({.m_body = Vehicles::BodyStyle::FIGHTER});
    m_camera.follow(m_frame, up, {}, PICTURE);
    const float level = view().y;
    follow(up, climbing, 3.0f);
    EXPECT_GT(view().y, level + 0.35f);
    follow(up, climbing * Vec3{1.0f, -1.0f, 1.0f}, 3.0f);
    EXPECT_LT(view().y, level - 0.35f);

    m_frame = Vehicles::frameOf({.m_body = Vehicles::BodyStyle::LIGHT_HELICOPTER});
    m_camera.follow(m_frame, up, {}, -1.0f);
    follow(up, climbing, 3.0f);
    EXPECT_NEAR(view().y, level, 0.01f);
}

TEST_F(ChaseCameraTest, ShowsTheWingsOfAPlaneInANarrowPicture) {
    m_frame = Vehicles::frameOf({.m_body = Vehicles::BodyStyle::FLOATPLANE});
    const auto shareSeen = [&](float width) {
        m_camera.setClearWidth(width);
        m_camera.follow(m_frame, {}, {}, -1.0f);
        const float away = length(m_camera.transform().translation - Vec3{0.0f, m_frame.m_roofHeight, 0.0f});
        return away * std::tan(0.5f * m_camera.lens().verticalFovRadians) * width / m_frame.m_aircraft.m_halfSpan;
    };
    EXPECT_GT(shareSeen(1.8f), 1.0f);
    EXPECT_GT(shareSeen(0.46f), 0.7f);
    EXPECT_LT(shareSeen(0.46f), 1.0f);
}

TEST_F(ChaseCameraTest, SeesTheGroundFarBelowAnAircraft) {
    m_camera.follow(m_frame, {}, {}, PICTURE);
    EXPECT_FLOAT_EQ(m_camera.lens().farZ, 1000.0f);
    m_frame = Vehicles::frameOf({.m_body = Vehicles::BodyStyle::AIRLINER});
    m_camera.follow(m_frame, {}, {}, PICTURE);
    EXPECT_GT(m_camera.lens().farZ, 30000.0f);
    EXPECT_GT(m_camera.lens().nearZ, 0.2f);
}

TEST_F(ChaseCameraTest, StaysAboveTheRoad) {
    m_camera.follow(m_frame, {}, {}, PICTURE);
    m_camera.orbit(0.0f, -10.0f);
    m_camera.zoom(100.0f);
    EXPECT_GT(m_camera.transform().translation.y, 0.3f);
}

TEST_F(ChaseCameraTest, WidensThePictureWithSpeed) {
    m_camera.follow(m_frame, {}, {}, PICTURE);
    const float standing = m_camera.lens().verticalFovRadians;
    follow({}, {0.0f, 0.0f, 50.0f}, 3.0f);
    EXPECT_GT(m_camera.lens().verticalFovRadians, standing + 0.2f);
    follow({}, {0.0f, 0.0f, 500.0f}, 3.0f);
    EXPECT_LT(m_camera.lens().verticalFovRadians, standing + 0.3f);
    EXPECT_TRUE(Junk::Render::isValid(m_camera.lens()));
}

}  // namespace
}  // namespace MakersDozen::Driving
