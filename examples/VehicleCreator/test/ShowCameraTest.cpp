#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <numbers>
#include <string_view>
#include <utility>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/Showroom.h"
#include "ShowCamera.h"

namespace MakersDozen::VehicleCreator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

constexpr float PI = std::numbers::pi_v<float>;
constexpr Exhibit CAR{};

ShowCamera cameraOn(VehicleView view, float aspect = 1.6f, const ClearArea& area = {}) {
    ShowCamera camera;
    camera.setExhibit(CAR);
    camera.setPicture(aspect, area);
    camera.show(view);
    camera.advance(-1.0f);
    return camera;
}

/// Where `point` falls in a picture of the height 1: 0 at the centre, +x right, +y up.
Vec2 seenAt(const ShowCamera& camera, const Vec3& point) {
    const Junk::Core::Transform stand = camera.transform();
    const Vec3 local = rotate(conjugate(stand.rotation), point - stand.translation);
    const float reach = -local.z * 2.0f * std::tan(camera.lens().verticalFovRadians * 0.5f);
    return {local.x / reach, local.y / reach};
}

struct Shown {
    std::string_view m_name{};
    VehicleView m_view = VehicleView::WHOLE;
};

class ShowCameraWholeTest : public testing::TestWithParam<Shown> {};

TEST_P(ShowCameraWholeTest, FitsTheVehicleIntoTheClearArea) {
    ASSERT_EQ(vehicleView(GetParam().m_name), GetParam().m_view);
    for (const float aspect : {0.5f, 1.0f, 2.2f}) {
        const ClearArea area{.m_left = 0.1f, .m_right = 0.7f, .m_bottom = 0.6f};
        const ShowCamera camera = cameraOn(GetParam().m_view, aspect, area);
        for (const float side : {-CAR.m_halfWidth, CAR.m_halfWidth}) {
            for (const float along : {CAR.m_tail, CAR.m_nose}) {
                for (const float height : {0.1f, 0.6f * CAR.m_height}) {
                    const Vec2 seen = seenAt(camera, {side, height, along});
                    EXPECT_GT(seen.x, (0.1f - 0.5f) * aspect);
                    EXPECT_LT(seen.x, (0.7f - 0.5f) * aspect);
                    EXPECT_GT(seen.y, 0.5f - 0.6f);
                    EXPECT_LT(seen.y, 0.5f);
                }
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(
    Views,
    ShowCameraWholeTest,
    testing::Values(
        Shown{"whole", VehicleView::WHOLE},
        Shown{"front", VehicleView::FRONT},
        Shown{"side", VehicleView::SIDE},
        Shown{"rear", VehicleView::REAR},
        Shown{"top", VehicleView::TOP}));

TEST(ShowCameraMastTest, FitsAMastIntoTheClearArea) {
    Exhibit boat{.m_nose = 3.3f, .m_tail = -3.3f, .m_halfWidth = 1.2f, .m_height = 8.5f};
    for (const VehicleView view : {VehicleView::WHOLE, VehicleView::FRONT, VehicleView::SIDE, VehicleView::REAR}) {
        for (const float aspect : {0.48f, 1.6f}) {
            SCOPED_TRACE(aspect);
            ShowCamera camera;
            camera.setExhibit(boat);
            camera.setPicture(aspect, {.m_top = 0.12f, .m_bottom = 0.55f});
            camera.show(view);
            camera.advance(-1.0f);
            EXPECT_LT(seenAt(camera, {0.0f, boat.m_height, 0.3f}).y, 0.5f - 0.12f);
            for (const float along : {boat.m_tail, boat.m_nose}) {
                EXPECT_GT(seenAt(camera, {0.0f, 0.0f, along}).y, 0.5f - 0.55f);
                EXPECT_LT(std::abs(seenAt(camera, {0.0f, 0.3f, along}).x), 0.5f * aspect);
            }
        }
    }
}

struct Place {
    ClearArea m_area{};
    /// The middle of the area in a picture twice as wide as high: 0 at the picture's centre, +x right, +y up, in
    /// picture heights.
    Vec2 m_middle{};
};

class SlidIntoAreaTest : public testing::TestWithParam<Place> {};

TEST_P(SlidIntoAreaTest, ShowsInTheMiddleOfTheAreaWhatWasInThatOfThePicture) {
    constexpr float FIELD_OF_VIEW = 1.2f;
    constexpr float DISTANCE = 6.0f;
    Junk::Core::Transform stand{.translation = {3.0f, 20.0f, -5.0f}};
    stand.rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.8f) * Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -0.3f);
    const Vec3 vehicle = stand.translation + rotate(stand.rotation, Vec3{0.0f, 0.0f, -DISTANCE});

    const Vec3 eye = slidIntoArea(stand, DISTANCE, FIELD_OF_VIEW, 2.0f, GetParam().m_area);

    const Vec3 local = rotate(conjugate(stand.rotation), vehicle - eye);
    const float reach = -local.z * 2.0f * std::tan(FIELD_OF_VIEW * 0.5f);
    EXPECT_NEAR(local.x / reach, GetParam().m_middle.x, 1.0e-4f);
    EXPECT_NEAR(local.y / reach, GetParam().m_middle.y, 1.0e-4f);
}

INSTANTIATE_TEST_SUITE_P(
    Areas,
    SlidIntoAreaTest,
    testing::Values(
        Place{ClearArea{}, Vec2{0.0f, 0.0f}},
        Place{ClearArea{.m_right = 0.7f}, Vec2{-0.3f, 0.0f}},
        Place{ClearArea{.m_bottom = 0.6f}, Vec2{0.0f, 0.2f}},
        Place{ClearArea{.m_left = 0.5f, .m_top = 0.1f}, Vec2{0.5f, -0.05f}},
        Place{ClearArea{.m_left = 0.7f, .m_right = 0.7f}, Vec2{0.0f, 0.0f}}));

TEST(SlidIntoAreaFloorTest, StaysAboveTheFloor) {
    const Junk::Core::Transform stand{.translation = {0.0f, 0.5f, 0.0f}};

    EXPECT_GT(slidIntoArea(stand, 10.0f, 1.2f, 1.0f, {.m_bottom = 0.3f}).y, 0.0f);
}

TEST(ShowCameraTest, KnowsNoOtherViews) {
    EXPECT_EQ(vehicleView("wheel"), VehicleView::WHEEL);
    EXPECT_EQ(vehicleView("cabin"), VehicleView::CABIN);
    EXPECT_EQ(vehicleView("engine"), VehicleView::ENGINE);
    EXPECT_FALSE(vehicleView("boot").has_value());
}

TEST(ShowCameraTest, FillsThePictureWithAWheel) {
    const ShowCamera camera = cameraOn(VehicleView::WHEEL);
    const Vec2 middle = seenAt(camera, CAR.m_wheel);
    const Vec2 top = seenAt(camera, CAR.m_wheel + Vec3{0.0f, CAR.m_wheelRadius, 0.0f});
    EXPECT_NEAR(length(middle), 0.0f, 0.01f);
    EXPECT_GT(top.y, 0.2f);
    EXPECT_LT(top.y, 0.5f);
}

TEST(ShowCameraTest, LooksDownOnAllOfTheEngine) {
    const ClearArea aboveASheet{.m_bottom = 0.54f};
    for (const auto& [aspect, area] : {std::pair{0.5f, aboveASheet}, std::pair{1.6f, ClearArea{}}}) {
        const ShowCamera camera = cameraOn(VehicleView::ENGINE, aspect, area);
        for (const float side : {CAR.m_engine.min.x, CAR.m_engine.max.x}) {
            for (const float along : {CAR.m_engine.min.z, CAR.m_engine.max.z}) {
                const Vec2 seen = seenAt(camera, {side, CAR.m_engine.max.y, along});
                EXPECT_LT(std::abs(seen.x), 0.5f * aspect);
                EXPECT_GT(seen.y, 0.5f - area.m_bottom);
                EXPECT_LT(seen.y, 0.5f);
            }
        }
        EXPECT_GT(camera.transform().translation.z, CAR.m_nose);
        EXPECT_LT(rotate(camera.transform().rotation, Vec3{0.0f, 0.0f, -1.0f}).y, -0.5f);
    }
}

TEST(ShowCameraTest, SitsInTheCabinAndLooksAhead) {
    const ShowCamera camera = cameraOn(VehicleView::CABIN);
    const Vec3 eye = camera.transform().translation;
    EXPECT_GT(eye.y, CAR.m_driver.y);
    EXPECT_LT(eye.y, CAR.m_height);
    EXPECT_LT(std::abs(eye.x), CAR.m_halfWidth);
    EXPECT_GT(rotate(camera.transform().rotation, Vec3{0.0f, 0.0f, -1.0f}).z, 0.8f);
}

TEST(ShowCameraTest, IsAsFarAcrossAsItIsTold) {
    Exhibit exhibit = CAR;
    exhibit.m_driverShare = 1.0f;
    ShowCamera camera;
    camera.setExhibit(exhibit);
    camera.show(VehicleView::CABIN);
    camera.advance(-1.0f);
    EXPECT_NEAR(camera.transform().translation.x, CAR.m_driver.x, 1.0e-3f);
}

TEST(ShowCameraTest, LooksAsFarDownAsItsDriverDoes) {
    Exhibit motorcycle = CAR;
    motorcycle.m_driverPitch = 0.6f;
    ShowCamera camera;
    camera.setExhibit(motorcycle);
    camera.setPicture(1.6f, {});
    camera.show(VehicleView::CABIN);
    camera.advance(-1.0f);

    const Vec3 place = camera.transform().translation;
    const Vec3 ahead{0.0f, -std::sin(0.6f), std::cos(0.6f)};
    EXPECT_NEAR(length(seenAt(camera, place + ahead)), 0.0f, 0.02f);
}

TEST(ShowCameraTest, StaysInItsPlaceInTheCabinInAnyPicture) {
    const ClearArea aboveASheet{.m_bottom = 0.54f};
    const ClearArea besideAPanel{.m_right = 0.6f};
    const Vec3 place = cameraOn(VehicleView::CABIN).transform().translation;
    EXPECT_GT(place.z, CAR.m_driver.z - 0.10f);
    for (const auto& [aspect, area] : {std::pair{0.5f, aboveASheet}, std::pair{1.6f, besideAPanel}}) {
        const ShowCamera camera = cameraOn(VehicleView::CABIN, aspect, area);
        EXPECT_NEAR(length(camera.transform().translation - place), 0.0f, 0.001f);
        const Vec2 middle{((area.m_left + area.m_right) * 0.5f - 0.5f) * aspect, 0.5f - 0.5f * area.m_bottom};
        const Vec2 seen = seenAt(camera, place + Vec3{0.0f, -0.22f, 1.0f});
        EXPECT_NEAR(seen.x, middle.x, 0.03f);
        EXPECT_NEAR(seen.y, middle.y, 0.03f);
    }
}

TEST(ShowCameraTest, SeesMostOfTheDashboardInANarrowPicture) {
    const ShowCamera camera = cameraOn(VehicleView::CABIN, 0.5f, {.m_bottom = 0.54f});
    const Vec3 place = camera.transform().translation;
    for (const float side : {-0.45f, 0.45f}) {
        EXPECT_LT(std::abs(seenAt(camera, place + Vec3{side, -0.22f, 1.0f}).x), 0.25f);
    }
}

TEST(ShowCameraTest, LooksAroundTheCabinWithoutLeavingItsPlace) {
    ShowCamera camera = cameraOn(VehicleView::CABIN);
    const Vec3 place = camera.transform().translation;
    const Vec2 before = seenAt(camera, place + Vec3{0.0f, 0.0f, 1.0f});
    camera.orbit(-0.2f, 0.2f);
    camera.advance(-1.0f);
    const Vec2 after = seenAt(camera, place + Vec3{0.0f, 0.0f, 1.0f});
    EXPECT_NEAR(length(camera.transform().translation - place), 0.0f, 0.001f);
    EXPECT_GT(after.x, before.x + 0.05f);
    EXPECT_LT(after.y, before.y - 0.05f);

    camera.orbit(0.0f, 9.0f);
    camera.advance(-1.0f);
    EXPECT_GT(rotate(camera.transform().rotation, Vec3{0.0f, 0.0f, -1.0f}).y, 0.6f);
}

TEST(ShowCameraTest, ZoomsWithItsLensInTheCabin) {
    ShowCamera camera = cameraOn(VehicleView::CABIN);
    const Vec3 place = camera.transform().translation;
    const float before = camera.lens().verticalFovRadians;
    camera.zoom(0.5f);
    camera.advance(-1.0f);
    EXPECT_LT(camera.lens().verticalFovRadians, 0.7f * before);
    EXPECT_NEAR(length(camera.transform().translation - place), 0.0f, 0.001f);
    camera.zoom(1.0e6f);
    camera.advance(-1.0f);
    EXPECT_LT(camera.lens().verticalFovRadians, 2.0f);
}

TEST(ShowCameraTest, ExposesForTheCabinInside) {
    EXPECT_EQ(cameraOn(VehicleView::WHOLE).exposure(), 1.0f);
    EXPECT_GT(cameraOn(VehicleView::CABIN).exposure(), 1.5f);
}

TEST(ShowCameraTest, TurnsAroundTheVehicle) {
    ShowCamera camera = cameraOn(VehicleView::FRONT);
    EXPECT_GT(camera.transform().translation.z, CAR.m_nose);
    camera.orbit(0.5f * PI, 0.0f);
    camera.advance(-1.0f);
    EXPECT_GT(camera.transform().translation.x, CAR.m_halfWidth);
    EXPECT_NEAR(seenAt(camera, {0.0f, 0.46f * CAR.m_height, -0.05f}).x, 0.0f, 0.001f);
}

TEST(ShowCameraTest, TurnsTheShorterWayToAView) {
    ShowCamera camera = cameraOn(VehicleView::FRONT);
    camera.orbit(3.0f * PI, 0.0f);
    camera.advance(-1.0f);
    camera.show(VehicleView::REAR);
    camera.advance(0.02f);
    EXPECT_LT(camera.transform().translation.z, CAR.m_tail);
}

TEST(ShowCameraTest, GlidesToWhereItIsSent) {
    ShowCamera camera = cameraOn(VehicleView::WHOLE);
    const Vec3 from = camera.transform().translation;
    camera.zoom(0.5f);
    camera.advance(0.05f);
    const float shortWay = length(camera.transform().translation - from);
    camera.advance(-1.0f);
    EXPECT_GT(shortWay, 0.1f);
    EXPECT_GT(length(camera.transform().translation - from), 2.0f * shortWay);
}

TEST(ShowCameraTest, StaysAboveTheFloorAndOutOfReach) {
    ShowCamera camera = cameraOn(VehicleView::SIDE);
    camera.orbit(0.0f, -3.0f);
    for (const float factor : {0.0001f, 100000.0f}) {
        camera.zoom(factor);
        camera.advance(-1.0f);
        EXPECT_GT(camera.transform().translation.y, 0.1f);
        EXPECT_LT(length(camera.transform().translation), 45.0f);
        EXPECT_TRUE(Junk::Render::isValid(camera.lens()));
    }
}

TEST(ShowCameraTest, PansWithThePointer) {
    ShowCamera camera = cameraOn(VehicleView::SIDE);
    const Vec3 middle{0.0f, 0.46f * CAR.m_height, -0.05f};
    const Vec2 before = seenAt(camera, middle);
    camera.pan(0.2f, 0.1f);
    camera.advance(-1.0f);
    EXPECT_NEAR(seenAt(camera, middle).x - before.x, 0.2f, 0.01f);
    EXPECT_NEAR(seenAt(camera, middle).y - before.y, 0.1f, 0.01f);
    camera.pan(50.0f, -50.0f);
    camera.advance(-1.0f);
    EXPECT_LT(std::abs(seenAt(camera, middle).x), 1.0f);
    EXPECT_LT(std::abs(seenAt(camera, middle).y), 1.0f);
}

TEST(ShowCameraTest, IgnoresAZoomThatIsNone) {
    ShowCamera camera = cameraOn(VehicleView::SIDE);
    const Vec3 from = camera.transform().translation;
    for (const float factor : {0.0f, -2.0f, std::numeric_limits<float>::quiet_NaN()}) {
        camera.zoom(factor);
        camera.advance(-1.0f);
        EXPECT_LT(length(camera.transform().translation - from), 0.001f);
    }
}

TEST(ShowCameraTest, FitsWideWingsIntoThePicture) {
    const Exhibit airliner{.m_nose = 19.0f, .m_tail = -18.0f, .m_halfWidth = 18.0f, .m_height = 11.7f};
    for (const VehicleView view :
         {VehicleView::WHOLE, VehicleView::FRONT, VehicleView::SIDE, VehicleView::REAR, VehicleView::TOP}) {
        for (const float aspect : {0.48f, 1.6f}) {
            ShowCamera camera;
            camera.setExhibit(airliner);
            camera.setPicture(aspect, {});
            camera.show(view);
            camera.advance(-1.0f);
            for (const Vec3& tip :
                 {Vec3{18.0f, 4.0f, -3.0f},
                  Vec3{-18.0f, 4.0f, -3.0f},
                  Vec3{0.0f, 11.7f, -17.0f},
                  Vec3{0.0f, 3.5f, 19.0f}}) {
                const Vec2 seen = seenAt(camera, tip);
                EXPECT_LT(std::abs(seen.x), 0.5f * aspect);
                EXPECT_LT(std::abs(seen.y), 0.5f);
            }
        }
    }
}

TEST(ShowCameraTest, KeepsTheNearestThatItDrawsAsFarAwayAsItsPictureIsLarge) {
    const float near = cameraOn(VehicleView::WHOLE).lens().nearZ;
    ShowCamera camera;
    camera.setExhibit({.m_nose = 19.0f, .m_tail = -18.0f, .m_halfWidth = 18.0f, .m_height = 11.7f});
    camera.show(VehicleView::WHOLE);
    camera.advance(-1.0f);

    EXPECT_GT(camera.lens().nearZ, 4.0f * near);
    EXPECT_GT(camera.lens().farZ, 2.0f * Vehicles::COUNTRY_REACH);
    EXPECT_LE(cameraOn(VehicleView::CABIN).lens().nearZ, 0.05f);
}

TEST(ShowCameraTest, GoesFartherAwayFromALargeVehicle) {
    ShowCamera camera;
    camera.setExhibit({.m_nose = 19.0f, .m_tail = -18.0f, .m_halfWidth = 18.0f, .m_height = 11.7f});
    camera.show(VehicleView::WHOLE);
    camera.advance(-1.0f);
    const float framed = length(camera.transform().translation);

    camera.zoom(100.0f);
    camera.advance(-1.0f);

    EXPECT_GT(length(camera.transform().translation), 1.3f * framed);
}

}  // namespace
}  // namespace MakersDozen::VehicleCreator
