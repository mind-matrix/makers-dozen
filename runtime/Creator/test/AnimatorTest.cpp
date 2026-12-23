#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

#include "CreatorTestData.h"
#include "Junk/Core/Quat.h"
#include "MakersDozen/Creator/Animator.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;

class AnimatorTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_NE(m_animator, nullptr);
        m_animator->setBody(m_body, 0.0f);
    }

    void run(float seconds) {
        for (float passed = 0.0f; passed < seconds; passed += FRAME) {
            m_animator->advance(FRAME);
        }
    }

    [[nodiscard]] std::size_t clip(const char* name) const {
        return m_library->findClip(name).value();
    }

    [[nodiscard]] Vec3 placeOf(const char* joint) const {
        return m_animator->globals()[Testing::bodySpace().findJoint(joint).value()].translation;
    }

    const BodyShape m_body = Testing::bodySpace().shape({});
    const std::unique_ptr<ArrayFile> m_file = ArrayFile::create(Testing::readData("motion.mdca"));
    const std::unique_ptr<MotionLibrary> m_library = MotionLibrary::create(*m_file, Testing::bodySpace().jointCount());
    const std::unique_ptr<Animator> m_animator = Animator::create(Testing::bodySpace(), *m_library);
};

TEST_F(AnimatorTest, StandsWithBothFeetOnTheGround) {
    m_animator->play(clip("idle"), true);
    run(2.0f);

    for (const char* foot : {"foot.L", "foot.R"}) {
        const float atRest = m_body.m_joints[Testing::bodySpace().findJoint(foot).value()].y;
        EXPECT_NEAR(placeOf(foot).y, atRest, 0.015f) << foot;
    }
}

TEST_F(AnimatorTest, LiftsOneFootAfterTheOtherWhenWalking) {
    m_animator->play(clip("walk"), true);
    run(0.5f);
    float highestLeft = 0.0f;
    float highestRight = 0.0f;
    float lowest = 1.0f;
    for (int frame = 0; frame < 120; ++frame) {
        m_animator->advance(FRAME);
        highestLeft = std::max(highestLeft, placeOf("foot.L").y);
        highestRight = std::max(highestRight, placeOf("foot.R").y);
        lowest = std::min({lowest, placeOf("foot.L").y, placeOf("foot.R").y});
    }
    const float atRest = m_body.m_joints[Testing::bodySpace().findJoint("foot.L").value()].y;

    EXPECT_GT(highestLeft, atRest + 0.05f);
    EXPECT_GT(highestRight, atRest + 0.05f);
    EXPECT_GT(lowest, atRest - 0.03f);
}

TEST_F(AnimatorTest, MovesSmoothlyFromClipToClip) {
    m_animator->play(clip("idle"), true);
    run(1.0f);
    Vec3 before = placeOf("wrist.L");
    m_animator->play(clip("wave"), false);
    float fastest = 0.0f;
    for (int frame = 0; frame < 60; ++frame) {
        m_animator->advance(FRAME);
        fastest = std::max(fastest, length(placeOf("wrist.L") - before));
        before = placeOf("wrist.L");
    }

    EXPECT_LT(fastest, 0.12f);
}

TEST_F(AnimatorTest, GoesBackToTheLoopAfterAClipThatPlaysOnce) {
    m_animator->play(clip("walk"), true);
    run(0.5f);
    m_animator->play(clip("wave"), false);
    EXPECT_EQ(m_animator->clip(), clip("wave"));

    run(m_library->duration(clip("wave")) + 1.0f);

    EXPECT_EQ(m_animator->clip(), clip("walk"));
}

TEST_F(AnimatorTest, BlinksNowAndThen) {
    m_animator->play(clip("idle"), true);
    float mostClosed = 0.0f;
    int openFrames = 0;
    for (int frame = 0; frame < 900; ++frame) {
        m_animator->advance(FRAME);
        mostClosed = std::max(mostClosed, m_animator->lidsClosed());
        openFrames += m_animator->lidsClosed() < 0.4f ? 1 : 0;
    }

    EXPECT_GT(mostClosed, 0.9f);
    EXPECT_GT(openFrames, 700);
}

TEST_F(AnimatorTest, HoldsStillWhenPaused) {
    m_animator->play(clip("run"), true);
    run(0.6f);
    m_animator->setPaused(true);
    run(1.0f);
    const Vec3 before = placeOf("foot.L");

    run(0.5f);

    EXPECT_LT(length(placeOf("foot.L") - before), 1.0e-3f);
}

TEST_F(AnimatorTest, OpensTheMouthWithTheJaw) {
    m_animator->play(clip("idle"), true);
    run(1.0f);
    const std::size_t jaw = Testing::bodySpace().findJoint("jaw").value();
    const Junk::Core::Quat closed = m_animator->locals()[jaw].rotation;

    m_animator->setExpression({.m_jawOpen = 1.0f});
    run(1.0f);

    const Junk::Core::Quat open = m_animator->locals()[jaw].rotation;
    EXPECT_LT(std::abs(closed.x * open.x + closed.y * open.y + closed.z * open.z + closed.w * open.w), 0.998f);
}

}  // namespace
}  // namespace MakersDozen::Creator
