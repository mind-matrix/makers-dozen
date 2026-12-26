#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

#include "PortraitCamera.h"

namespace MakersDozen::CharacterCreator {

namespace {

using Junk::Core::Vec3;

constexpr Sitter TALL{.m_eyes = {0.0f, 1.70f, 0.10f}, .m_height = 1.82f};

PortraitCamera cameraOn(PortraitView view, float aspect, const ClearArea& area) {
    PortraitCamera camera;
    camera.setSitter(TALL);
    camera.setPicture(aspect, area);
    camera.frame(view);
    camera.advance(-1.0f);
    return camera;
}

/// Where `point` falls in a picture of width `aspect` and height 1: 0 at the centre, +x right, +y up.
Junk::Core::Vec2 seenAt(const PortraitCamera& camera, const Vec3& point) {
    const Junk::Core::Transform stand = camera.transform();
    const Vec3 local = rotate(conjugate(stand.rotation), point - stand.translation);
    const float reach = -local.z * 2.0f * std::tan(camera.lens().verticalFovRadians * 0.5f);
    return {local.x / reach, local.y / reach};
}

TEST(PortraitCameraTest, fullViewShowsHeadAndFeet) {
    const PortraitCamera camera = cameraOn(PortraitView::FULL, 1.0f, {});
    EXPECT_LT(seenAt(camera, {0.0f, 1.82f, 0.0f}).y, 0.5f);
    EXPECT_GT(seenAt(camera, {0.0f, 0.0f, 0.0f}).y, -0.5f);
}

TEST(PortraitCameraTest, faceViewPutsTheEyesNearTheMiddle) {
    const PortraitCamera camera = cameraOn(PortraitView::FACE, 1.0f, {});
    const Junk::Core::Vec2 eyes = seenAt(camera, TALL.m_eyes);
    EXPECT_NEAR(eyes.x, 0.0f, 0.01f);
    EXPECT_NEAR(eyes.y, 0.0f, 0.12f);
}

TEST(PortraitCameraTest, coveredPartsOfThePictureStayClear) {
    const PortraitCamera camera = cameraOn(PortraitView::FULL, 0.5f, {.m_bottom = 0.5f});
    EXPECT_GT(seenAt(camera, {0.0f, 0.0f, 0.0f}).y, 0.0f);
    EXPECT_LT(seenAt(camera, {0.0f, 1.82f, 0.0f}).y, 0.5f);
}

TEST(PortraitCameraTest, turningKeepsTheCharacterInTheMiddle) {
    PortraitCamera camera = cameraOn(PortraitView::FULL, 1.0f, {});
    camera.orbit(1.3f, 0.2f);
    camera.advance(-1.0f);
    EXPECT_NEAR(seenAt(camera, {0.0f, 1.82f * 0.505f, 0.0f}).x, 0.0f, 0.001f);
}

TEST(PortraitCameraTest, turnsTheShorterWay) {
    PortraitCamera camera = cameraOn(PortraitView::FULL, 1.0f, {});
    camera.orbit(3.0f, 0.0f);
    camera.turnTo(-3.0f);
    camera.advance(-1.0f);
    EXPECT_NEAR(camera.yaw(), 2.0f * std::numbers::pi_v<float> - 3.0f, 1.0e-4f);
}

TEST(PortraitCameraTest, aQuarterTurnShowsTheLeftSide) {
    PortraitCamera camera = cameraOn(PortraitView::FULL, 1.0f, {});
    camera.turnTo(std::numbers::pi_v<float> * 0.5f);
    camera.advance(-1.0f);
    EXPECT_GT(camera.transform().translation.x, 1.0f);
}

TEST(PortraitCameraTest, zoomStopsShortOfTheSkin) {
    PortraitCamera camera = cameraOn(PortraitView::FACE, 1.0f, {});
    for (int step = 0; step < 50; ++step) {
        camera.zoom(0.5f);
    }
    camera.advance(-1.0f);
    EXPECT_GE(camera.distance(), 0.23f);
}

TEST(PortraitCameraTest, glidesToANewView) {
    PortraitCamera camera = cameraOn(PortraitView::FULL, 1.0f, {});
    const float far = camera.distance();
    camera.frame(PortraitView::FACE);
    camera.advance(0.05f);
    const float between = camera.distance();
    camera.advance(-1.0f);
    EXPECT_LT(between, far);
    EXPECT_LT(camera.distance(), between);
}

TEST(PortraitCameraTest, handsAreSeenFromAbove) {
    const PortraitCamera camera = cameraOn(PortraitView::HANDS, 1.0f, {});
    const Vec3 hands{0.0f, 1.05f, 0.30f};
    EXPECT_GT(camera.transform().translation.y, hands.y + 0.2f);
    const Junk::Core::Vec2 seen = seenAt(camera, hands);
    EXPECT_NEAR(seen.x, 0.0f, 0.01f);
    EXPECT_NEAR(seen.y, 0.0f, 0.2f);
}

TEST(PortraitCameraTest, knowsItsViewsByName) {
    EXPECT_EQ(portraitView("face"), PortraitView::FACE);
    EXPECT_FALSE(portraitView("back").has_value());
}

}  // namespace

}  // namespace MakersDozen::CharacterCreator
