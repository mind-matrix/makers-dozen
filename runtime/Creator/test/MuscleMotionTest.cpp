#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "CreatorTestData.h"
#include "Junk/Core/Quat.h"
#include "MakersDozen/Creator/MuscleMotion.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;
constexpr float RIGHT_ANGLE = 1.5707963f;

class MuscleMotionTest : public testing::Test {
protected:
    MuscleMotionTest() :
            m_body(Testing::bodySpace().shape({})),
            m_motion(MuscleMotion::create(Testing::bodyFile(), Testing::bodySpace())),
            m_moved(m_body.m_joints.size()) {
        m_motion->shape(m_body, 1.0f);
    }

    [[nodiscard]] static std::size_t muscle(const std::string& name) {
        const std::vector<std::string> names = Testing::bodyFile().lines("muscles");
        return static_cast<std::size_t>(std::ranges::find(names, name) - names.begin());
    }

    /// Turns `joints`, the first of which carries the others, by `angle` around `axis`.
    void turn(const std::vector<std::string>& joints, const Vec3& axis, float angle) {
        const Quat turned = Quat::fromAxisAngle(axis, angle);
        const Vec3 pivot = m_body.m_joints[*Testing::bodySpace().findJoint(joints.front())];
        for (const std::string& name : joints) {
            m_moved[*Testing::bodySpace().findJoint(name)] = {
                .translation = pivot - rotate(turned, pivot), .rotation = turned};
        }
    }

    void run(int frames) {
        for (int frame = 0; frame < frames; ++frame) {
            m_motion->advance(FRAME, m_moved);
        }
    }

    BodyShape m_body;
    std::unique_ptr<MuscleMotion> m_motion;
    std::vector<Transform> m_moved;
};

TEST_F(MuscleMotionTest, KnowsTheMusclesOfBothSides) {
    EXPECT_EQ(m_motion->size(), 16u);
}

TEST_F(MuscleMotionTest, SwellsTheThighAndCalfOfABentKnee) {
    turn({"lowerleg01.L", "foot.L", "toe3-1.L"}, {1.0f, 0.0f, 0.0f}, RIGHT_ANGLE);

    run(60);

    EXPECT_GT(m_motion->swelling(muscle("hamstrings.L")), 0.005f);
    EXPECT_LT(m_motion->swelling(muscle("hamstrings.R")), 0.001f);
}

TEST_F(MuscleMotionTest, SwellsTheBicepsOfABentArm) {
    const std::size_t elbow = *Testing::bodySpace().findJoint("lowerarm01.R");
    const Vec3 upperArm = m_body.m_joints[elbow] - m_body.m_joints[*Testing::bodySpace().findJoint("upperarm01.R")];
    turn({"lowerarm01.R", "wrist.R"}, normalize(cross(upperArm, Vec3{0.0f, 0.0f, 1.0f})), RIGHT_ANGLE);

    run(60);

    EXPECT_GT(m_motion->swelling(muscle("biceps.R")), 0.008f);
    EXPECT_LT(m_motion->swelling(muscle("biceps.L")), 0.002f);
}

TEST_F(MuscleMotionTest, SwellsLessOnAWeakBody) {
    turn({"lowerleg01.L", "foot.L", "toe3-1.L"}, {1.0f, 0.0f, 0.0f}, RIGHT_ANGLE);
    run(60);
    const float strong = m_motion->swelling(muscle("hamstrings.L"));

    m_motion->shape(m_body, 0.0f);
    run(60);

    EXPECT_LT(m_motion->swelling(muscle("hamstrings.L")), strong * 0.5f);
}

TEST_F(MuscleMotionTest, ShakesWhenTheBodyLandsAndCalmsDown) {
    for (int frame = 0; frame < 20; ++frame) {
        for (Transform& joint : m_moved) {
            joint.translation.y -= 1.5f * FRAME;
        }
        m_motion->advance(FRAME, m_moved);
    }
    run(1);
    const float landed = m_motion->behind(muscle("calf.L")).y;

    run(60);

    EXPECT_LT(landed, -0.003f);
    EXPECT_LT(length(m_motion->behind(muscle("calf.L"))), 0.0005f);
}

}  // namespace
}  // namespace MakersDozen::Creator
