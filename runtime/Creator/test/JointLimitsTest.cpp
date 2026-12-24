#include <gtest/gtest.h>

#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/JointLimits.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float DEGREE = std::numbers::pi_v<float> / 180.0f;

class JointLimitsTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_NE(m_limits, nullptr);
    }

    [[nodiscard]] static std::size_t joint(const std::string& name) {
        return Testing::bodySpace().findJoint(name).value();
    }

    /// Bends the joint `name` by `degrees` about the axis that is square to its bone and to `inwards`, the way its
    /// finger or limb folds.
    void fold(const std::string& name, const std::string& next, const Vec3& inwards, float degrees) {
        const Vec3 bone = m_rest[joint(next)] - m_rest[joint(name)];
        m_locals[joint(name)].rotation = Quat::fromAxisAngle(normalize(cross(bone, inwards)), degrees * DEGREE);
    }

    /// How far the joint `name` is turned, in degrees.
    [[nodiscard]] float turned(const std::string& name) const {
        const Quat& turn = m_locals[joint(name)].rotation;
        return 2.0f * std::atan2(length(Vec3{turn.x, turn.y, turn.z}), std::abs(turn.w)) / DEGREE;
    }

    /// Which way the palm of the left hand faces at rest.
    [[nodiscard]] Vec3 palm() const {
        const Vec3 wrist = m_rest[joint("wrist.L")];
        return normalize(cross(m_rest[joint("finger5-1.L")] - wrist, m_rest[joint("finger2-1.L")] - wrist));
    }

    const ArrayFile& m_motion = Testing::motionFile();
    const std::vector<Vec3> m_rest = Testing::bodySpace().shape({}).m_joints;
    const std::unique_ptr<JointLimits> m_limits = JointLimits::create(m_motion, m_rest.size());
    std::vector<Transform> m_locals = std::vector<Transform>(m_rest.size());
};

TEST_F(JointLimitsTest, LeavesABodyAtRestAlone) {
    EXPECT_EQ(m_limits->beyond(m_locals), 0.0f);

    m_limits->hold(m_locals);

    for (const Transform& local : m_locals) {
        EXPECT_EQ(local.rotation, Quat{});
    }
}

TEST_F(JointLimitsTest, LeavesAFingerThatIsBentLikeOneAlone) {
    fold("finger3-2.L", "finger3-3.L", palm(), 80.0f);

    m_limits->hold(m_locals);

    EXPECT_NEAR(turned("finger3-2.L"), 80.0f, 2.0f);
}

TEST_F(JointLimitsTest, KeepsAFingerFromBendingBackwards) {
    fold("finger3-2.L", "finger3-3.L", palm(), -60.0f);

    EXPECT_GT(m_limits->beyond(m_locals), 40.0f * DEGREE);
    m_limits->hold(m_locals);

    EXPECT_LT(turned("finger3-2.L"), 20.0f);
    EXPECT_LT(m_limits->beyond(m_locals), 0.2f * DEGREE);
}

TEST_F(JointLimitsTest, KeepsAFingerFromBendingSideways) {
    const Vec3 bone = m_rest[joint("finger2-3.L")] - m_rest[joint("finger2-2.L")];
    fold("finger2-2.L", "finger2-3.L", cross(bone, palm()), 40.0f);

    m_limits->hold(m_locals);

    EXPECT_LT(turned("finger2-2.L"), 10.0f);
}

TEST_F(JointLimitsTest, KeepsKneesFromBendingBackwards) {
    for (const std::string side : {".L", ".R"}) {
        fold("lowerleg01" + side, "foot" + side, {0.0f, 0.0f, 1.0f}, 50.0f);

        m_limits->hold(m_locals);

        EXPECT_LT(turned("lowerleg01" + side), 15.0f) << side;
    }
}

}  // namespace
}  // namespace MakersDozen::Creator
