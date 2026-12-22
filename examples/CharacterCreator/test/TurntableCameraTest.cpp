#include <gtest/gtest.h>

#include <numbers>

#include "Junk/Core/Aabb.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/Camera.h"
#include "TurntableCamera.h"

namespace MakersDozen::CharacterCreator {
namespace {

using Junk::Core::Vec3;

constexpr float TOLERANCE = 1e-4f;
constexpr float PI = std::numbers::pi_v<float>;
constexpr float TAN_HALF_FIELD_OF_VIEW = 0.30933625f;
constexpr float SIN_PITCH = 0.11971221f;
constexpr float COS_PITCH = 0.99280864f;
constexpr Junk::Core::Aabb FIGURE{.min = {-1.0f, 0.0f, -1.0f}, .max = {1.0f, 2.0f, 1.0f}};
constexpr float FIGURE_DISTANCE = 6.0471893f;
constexpr Junk::Core::Aabb TALL_FIGURE{.min = {-2.0f, -1.0f, -2.0f}, .max = {2.0f, 3.0f, 2.0f}};
constexpr float TALL_FIGURE_DISTANCE = 12.0943787f;
constexpr Junk::Core::Aabb SHORT_FIGURE{.min = {-0.5f, 0.5f, -0.5f}, .max = {0.5f, 1.5f, 0.5f}};

Vec3 inCameraSpace(const TurntableCamera& camera, Vec3 point) {
    const Junk::Core::Transform transform = camera.transform();
    return Junk::Core::rotate(Junk::Core::conjugate(transform.rotation), point - transform.translation);
}

class TurntableCameraTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_camera.frame(FIGURE);
        m_camera.setView(1.0f, ViewArea{});
    }

    TurntableCamera m_camera{};
};

TEST_F(TurntableCameraTest, FramesTheSphereAroundTheBoundsWithAMargin) {
    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE, TOLERANCE);
}

TEST_F(TurntableCameraTest, StartsOnThePlusZSideLookingSlightlyDown) {
    const Vec3 position = m_camera.transform().translation;

    EXPECT_NEAR(position.x, 0.0f, TOLERANCE);
    EXPECT_NEAR(position.y, 1.0f + SIN_PITCH * FIGURE_DISTANCE, TOLERANCE);
    EXPECT_NEAR(position.z, COS_PITCH * FIGURE_DISTANCE, TOLERANCE);
}

TEST_F(TurntableCameraTest, KeepsTheCharacterCentredInTheWholePicture) {
    const Vec3 centre = inCameraSpace(m_camera, Vec3{0.0f, 1.0f, 0.0f});

    EXPECT_NEAR(centre.x, 0.0f, TOLERANCE);
    EXPECT_NEAR(centre.y, 0.0f, TOLERANCE);
    EXPECT_NEAR(centre.z, -FIGURE_DISTANCE, TOLERANCE);
}

TEST_F(TurntableCameraTest, ANarrowPictureFitsTheCharacterToItsWidth) {
    m_camera.setView(0.5f, ViewArea{});

    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE * 2.0f, TOLERANCE * 2.0f);
}

TEST_F(TurntableCameraTest, ShowsTheCharacterAtTheCentreOfItsViewArea) {
    const float aspect = 16.0f / 9.0f;
    m_camera.setView(aspect, ViewArea{.m_centre = {-0.3f, 0.2f}, .m_size = {0.7f, 0.8f}});
    const Vec3 centre = inCameraSpace(m_camera, Vec3{0.0f, 1.0f, 0.0f});

    EXPECT_NEAR(centre.x / -centre.z / (TAN_HALF_FIELD_OF_VIEW * aspect), -0.3f, TOLERANCE);
    EXPECT_NEAR(centre.y / -centre.z / TAN_HALF_FIELD_OF_VIEW, 0.2f, TOLERANCE);
}

TEST_F(TurntableCameraTest, ASmallerViewAreaMovesTheCameraBack) {
    m_camera.setView(1.0f, ViewArea{.m_size = {1.0f, 0.5f}});

    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE * 2.0f, TOLERANCE * 2.0f);
}

TEST_F(TurntableCameraTest, AViewWithoutSizeOrAspectIsTheWholeSquarePicture) {
    m_camera.setView(-2.0f, ViewArea{.m_size = {0.0f, -1.0f}});
    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE, TOLERANCE);

    m_camera.setView(0.0f, ViewArea{});
    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE, TOLERANCE);
}

TEST_F(TurntableCameraTest, TurningAQuarterPutsTheCameraOnThePlusXSide) {
    m_camera.turn(PI / 2.0f);
    const Vec3 position = m_camera.transform().translation;

    EXPECT_NEAR(position.x, COS_PITCH * FIGURE_DISTANCE, TOLERANCE);
    EXPECT_NEAR(position.z, 0.0f, TOLERANCE);
}

TEST_F(TurntableCameraTest, TurningWrapsWithinAWholeTurn) {
    m_camera.turn(4.0f * PI + 0.5f);
    EXPECT_NEAR(m_camera.yaw(), 0.5f, TOLERANCE);

    m_camera.turn(-0.75f);
    EXPECT_NEAR(m_camera.yaw(), -0.25f, TOLERANCE);
}

TEST_F(TurntableCameraTest, ZoomScalesTheDistanceWithinItsLimits) {
    m_camera.zoom(2.0f);
    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE * 2.0f, TOLERANCE * 2.0f);

    m_camera.zoom(10.0f);
    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE * 3.0f, TOLERANCE * 3.0f);

    m_camera.zoom(0.001f);
    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE * 0.1f, TOLERANCE);
}

TEST_F(TurntableCameraTest, ZoomIgnoresAFactorThatIsNotPositive) {
    m_camera.zoom(0.0f);
    m_camera.zoom(-2.0f);

    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE, TOLERANCE);
}

TEST_F(TurntableCameraTest, FramingAgainResetsTurnAndZoom) {
    m_camera.turn(1.0f);
    m_camera.zoom(2.0f);
    m_camera.frame(FIGURE);

    EXPECT_EQ(m_camera.yaw(), 0.0f);
    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE, TOLERANCE);
}

Junk::Core::Vec2 onPicture(const TurntableCamera& camera, Vec3 point) {
    const Vec3 seen = inCameraSpace(camera, point);
    return Junk::Core::Vec2{seen.x / (-seen.z * TAN_HALF_FIELD_OF_VIEW), seen.y / (-seen.z * TAN_HALF_FIELD_OF_VIEW)};
}

Vec3 underPicture(const TurntableCamera& camera, Junk::Core::Vec2 at) {
    const Junk::Core::Transform transform = camera.transform();
    const float depth = camera.distance();
    return transform.translation +
           Junk::Core::rotate(
               transform.rotation,
               Vec3{at.x * depth * TAN_HALF_FIELD_OF_VIEW, at.y * depth * TAN_HALF_FIELD_OF_VIEW, -depth});
}

TEST_F(TurntableCameraTest, PanningSlidesTheCharacterWithTheDrag) {
    m_camera.pan(Junk::Core::Vec2{0.1f, -0.05f});
    const Junk::Core::Vec2 centre = onPicture(m_camera, Vec3{0.0f, 1.0f, 0.0f});

    EXPECT_NEAR(centre.x, 0.2f, TOLERANCE);
    EXPECT_NEAR(centre.y, -0.1f, TOLERANCE);
    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE, TOLERANCE);
}

TEST_F(TurntableCameraTest, PanningKeepsThePointLookedAtWithinTheCharactersSphere) {
    m_camera.pan(Junk::Core::Vec2{-10.0f, 0.0f});
    const Vec3 seen = inCameraSpace(m_camera, Vec3{0.0f, 1.0f, 0.0f});

    EXPECT_NEAR(seen.x, -1.7320508f, TOLERANCE);
    EXPECT_NEAR(seen.y, 0.0f, TOLERANCE);

    m_camera.resetFocus();
    m_camera.pan(Junk::Core::Vec2{0.0f, 0.7f});
    EXPECT_NEAR(inCameraSpace(m_camera, Vec3{0.0f, 1.0f, 0.0f}).y, 1.7320508f, TOLERANCE);
}

TEST_F(TurntableCameraTest, ResettingTheFocusOrFramingAgainLooksAtTheCentreAgain) {
    m_camera.turn(1.0f);
    m_camera.zoomAt(0.5f, Junk::Core::Vec2{0.3f, 0.3f});
    m_camera.pan(Junk::Core::Vec2{0.1f, 0.1f});
    m_camera.resetFocus();
    Junk::Core::Vec2 centre = onPicture(m_camera, Vec3{0.0f, 1.0f, 0.0f});
    EXPECT_NEAR(centre.x, 0.0f, TOLERANCE);
    EXPECT_NEAR(centre.y, 0.0f, TOLERANCE);
    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE, TOLERANCE);
    EXPECT_NEAR(m_camera.yaw(), 1.0f, TOLERANCE);

    m_camera.pan(Junk::Core::Vec2{0.1f, 0.1f});
    m_camera.frame(FIGURE);
    centre = onPicture(m_camera, Vec3{0.0f, 1.0f, 0.0f});
    EXPECT_NEAR(centre.x, 0.0f, TOLERANCE);
    EXPECT_NEAR(centre.y, 0.0f, TOLERANCE);
}

TEST_F(TurntableCameraTest, ZoomingAtAPointKeepsThatPointOfTheCharacterUnderIt) {
    const Junk::Core::Vec2 at{0.5f, 0.25f};
    const Vec3 point = underPicture(m_camera, at);
    m_camera.zoomAt(0.5f, at);
    const Junk::Core::Vec2 after = onPicture(m_camera, point);

    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE * 0.5f, TOLERANCE);
    EXPECT_NEAR(after.x, at.x, TOLERANCE);
    EXPECT_NEAR(after.y, at.y, TOLERANCE);
}

TEST_F(TurntableCameraTest, ZoomingAtAPointPansOnlyAsFarAsTheZoomLimitAllows) {
    const Junk::Core::Vec2 at{0.1f, 0.0f};
    m_camera.zoom(0.2f);
    const Vec3 point = underPicture(m_camera, at);
    m_camera.zoomAt(0.001f, at);
    const Junk::Core::Vec2 after = onPicture(m_camera, point);

    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE * 0.1f, TOLERANCE);
    EXPECT_NEAR(after.x, at.x, TOLERANCE * 10.0f);
    EXPECT_NEAR(after.y, at.y, TOLERANCE * 10.0f);
}

TEST_F(TurntableCameraTest, ZoomingAtTheViewAreasCentreKeepsTheCharacterThere) {
    m_camera.setView(2.0f, ViewArea{.m_centre = {0.5f, 0.3f}, .m_size = {0.5f, 0.5f}});
    m_camera.zoomAt(0.5f, Junk::Core::Vec2{0.5f, 0.3f});
    const Vec3 seen = inCameraSpace(m_camera, Vec3{0.0f, 1.0f, 0.0f});

    EXPECT_NEAR(seen.x / (-seen.z * TAN_HALF_FIELD_OF_VIEW * 2.0f), 0.5f, TOLERANCE);
    EXPECT_NEAR(seen.y / (-seen.z * TAN_HALF_FIELD_OF_VIEW), 0.3f, TOLERANCE);
}

TEST_F(TurntableCameraTest, ZoomingAtAPointIgnoresAFactorThatIsNotPositive) {
    m_camera.zoomAt(0.0f, Junk::Core::Vec2{0.5f, 0.5f});
    const Junk::Core::Vec2 centre = onPicture(m_camera, Vec3{0.0f, 1.0f, 0.0f});

    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE, TOLERANCE);
    EXPECT_NEAR(centre.x, 0.0f, TOLERANCE);
}

TEST_F(TurntableCameraTest, EmptyBoundsFrameAUnitBoxAroundTheOrigin) {
    m_camera.frame(Junk::Core::Aabb{});

    EXPECT_NEAR(m_camera.distance(), 3.0235947f, TOLERANCE);
    EXPECT_NEAR(inCameraSpace(m_camera, Vec3{}).y, 0.0f, TOLERANCE);
}

TEST_F(TurntableCameraTest, FollowCatchesUpQuicklyWithALargerCharacter) {
    m_camera.follow(TALL_FIGURE, TurntableCamera::GROW_SECONDS);

    EXPECT_NEAR(m_camera.distance(), 9.8697421f, TOLERANCE);
}

TEST_F(TurntableCameraTest, FollowClosesInSlowlyOnASmallerCharacter) {
    m_camera.follow(SHORT_FIGURE, TurntableCamera::GROW_SECONDS);

    EXPECT_NEAR(m_camera.distance(), 5.7594563f, TOLERANCE);
}

TEST_F(TurntableCameraTest, FollowSettlesOnTheNewBounds) {
    m_camera.follow(TALL_FIGURE, 100.0f);

    EXPECT_NEAR(m_camera.distance(), TALL_FIGURE_DISTANCE, TOLERANCE * 2.0f);
}

TEST_F(TurntableCameraTest, FollowMovesTheCentreTowardTheNewBounds) {
    m_camera.follow(Junk::Core::Aabb{.min = {1.0f, 0.0f, -1.0f}, .max = {3.0f, 2.0f, 1.0f}}, 100.0f);

    EXPECT_NEAR(inCameraSpace(m_camera, Vec3{2.0f, 1.0f, 0.0f}).x, 0.0f, TOLERANCE);
}

TEST_F(TurntableCameraTest, FollowKeepsTheTurnAndZoom) {
    m_camera.turn(1.0f);
    m_camera.zoom(2.0f);
    m_camera.follow(TALL_FIGURE, 100.0f);

    EXPECT_NEAR(m_camera.yaw(), 1.0f, TOLERANCE);
    EXPECT_NEAR(m_camera.distance(), TALL_FIGURE_DISTANCE * 2.0f, TOLERANCE * 4.0f);
}

TEST_F(TurntableCameraTest, FollowIgnoresEmptyBoundsAndNoTime) {
    m_camera.follow(Junk::Core::Aabb{}, 1.0f);
    m_camera.follow(TALL_FIGURE, 0.0f);
    m_camera.follow(TALL_FIGURE, -1.0f);

    EXPECT_NEAR(m_camera.distance(), FIGURE_DISTANCE, TOLERANCE);
}

TEST_F(TurntableCameraTest, ClipPlanesEncloseTheCharacter) {
    const Junk::Render::Camera camera = m_camera.camera();
    const float radius = 1.7320508f;

    EXPECT_EQ(camera.verticalFovRadians, TurntableCamera::FIELD_OF_VIEW_RADIANS);
    EXPECT_GT(camera.nearZ, 0.0f);
    EXPECT_LT(camera.nearZ, FIGURE_DISTANCE - radius);
    EXPECT_GT(camera.farZ, FIGURE_DISTANCE + radius);
}

}  // namespace
}  // namespace MakersDozen::CharacterCreator
