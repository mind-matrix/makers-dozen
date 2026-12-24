#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <string>
#include <vector>

#include "CreatorTestData.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/FleshJoints.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float DEGREE = std::numbers::pi_v<float> / 180.0f;

/// The turn by `degrees` about `axis`.
Quat turned(const Vec3& axis, float degrees) {
    const Vec3 unit = normalize(axis);
    const float half = std::sin(degrees * DEGREE * 0.5f);
    return {unit.x * half, unit.y * half, unit.z * half, std::cos(degrees * DEGREE * 0.5f)};
}

class FleshJointsTest : public ::testing::Test {
protected:
    void SetUp() override {
        for (std::size_t joint = 0; joint < m_locals.size(); ++joint) {
            const std::int16_t parent = m_space.jointParents()[joint];
            m_locals[joint].translation =
                m_body.m_joints[joint] - (parent < 0 ? Vec3{} : m_body.m_joints[static_cast<std::size_t>(parent)]);
        }
    }

    [[nodiscard]] std::size_t joint(const std::string& name) const {
        return *m_space.findJoint(name);
    }

    [[nodiscard]] Vec3 along(const std::string& from, const std::string& to) const {
        return m_body.m_joints[joint(to)] - m_body.m_joints[joint(from)];
    }

    /// The axis a joint of a limb bends about, from the bones before and after it.
    [[nodiscard]] Vec3 hinge(const std::string& before, const std::string& at, const std::string& after) const {
        return cross(along(before, at), along(at, after));
    }

    void place(std::size_t from) {
        for (std::size_t at = from; at < m_locals.size(); ++at) {
            const std::int16_t parent = m_space.jointParents()[at];
            m_globals[at] =
                parent < 0 ? m_locals[at] : compose(m_globals[static_cast<std::size_t>(parent)], m_locals[at]);
        }
    }

    void carry() {
        place(0);
        m_space.flesh().carry(m_globals, m_body.m_joints, m_body.m_height / m_space.templateHeight(), m_locals);
        place(m_space.flesh().first());
    }

    /// The volume of the skin in the pose taken, in cubic metres.
    [[nodiscard]] double volume() const {
        const RefinedSurface& surface = m_space.surface();
        std::vector<Vec3> skin(surface.surfaceSize());
        for (std::size_t vertex = 0; vertex < skin.size(); ++vertex) {
            const JointInfluences& moves = surface.influences()[vertex];
            for (std::size_t slot = 0; slot < JointInfluences::COUNT; ++slot) {
                const Transform& by = m_globals[moves.m_joints[slot]];
                const Vec3 place = m_body.m_surface.m_positions[vertex] - m_body.m_joints[moves.m_joints[slot]];
                skin[vertex] =
                    skin[vertex] + transformPoint(by, place) * (static_cast<float>(moves.m_weights[slot]) / 255.0f);
            }
        }
        double sum = 0.0;
        const std::span<const std::uint32_t> triangles = surface.triangles();
        const auto at = [&](std::size_t corner) { return skin[surface.sources()[triangles[corner]]]; };
        for (std::size_t corner = 0; corner < triangles.size(); corner += 3) {
            sum += dot(at(corner), cross(at(corner + 1), at(corner + 2))) / 6.0;
        }
        return sum;
    }

    const BodySpace& m_space = Testing::bodySpace();
    BodyShape m_body = m_space.shape(CharacterRecipe{});
    std::vector<Transform> m_locals{m_space.jointCount()};
    std::vector<Transform> m_globals{m_space.jointCount()};
};

TEST_F(FleshJointsTest, StayInPlaceWhileNoBoneIsTurned) {
    carry();

    for (std::size_t at = m_space.flesh().first(); at < m_globals.size(); ++at) {
        EXPECT_LT(length(m_globals[at].translation - m_body.m_joints[at]), 1.0e-5f) << at;
        EXPECT_NEAR(std::abs(m_globals[at].rotation.w), 1.0f, 1.0e-6f) << at;
    }
}

TEST_F(FleshJointsTest, OfAnElbowTurnPartOfTheWayWithTheForearm) {
    m_locals[joint("lowerarm01.L")].rotation = turned(hinge("upperarm01.L", "lowerarm01.L", "wrist.L"), 90.0f);

    carry();

    for (const std::string name : {"elbowFlesh1.L", "elbowFlesh2.L"}) {
        const float angle = 2.0f * std::acos(std::min(std::abs(m_locals[joint(name)].rotation.w), 1.0f)) / DEGREE;
        EXPECT_GT(angle, 3.0f) << name;
        EXPECT_LT(angle, 87.0f) << name;
    }
}

TEST_F(FleshJointsTest, OfOneSideDoNotMoveWithTheOtherSidesLimbs) {
    m_locals[joint("lowerleg01.L")].rotation = turned({1.0f, 0.0f, 0.0f}, 90.0f);

    carry();

    EXPECT_LT(length(m_globals[joint("kneeFlesh1.R")].translation - m_body.m_joints[joint("kneeFlesh1.R")]), 1.0e-5f);
}

TEST_F(FleshJointsTest, KeepTheVolumeOfTheBodyWhenEveryLimbIsBent) {
    carry();
    const double standing = volume();
    for (const std::string side : {".L", ".R"}) {
        const float sign = side == ".L" ? 1.0f : -1.0f;
        const Vec3 elbow = hinge("upperarm01" + side, "lowerarm01" + side, "wrist" + side);
        m_locals[joint("lowerarm01" + side)].rotation = turned(elbow, 100.0f);
        m_locals[joint("upperarm01" + side)].rotation = turned({0.0f, 0.0f, 1.0f}, 45.0f * sign);
        m_locals[joint("upperleg01" + side)].rotation = turned({1.0f, 0.0f, 0.0f}, -80.0f);
        m_locals[joint("lowerleg01" + side)].rotation = turned({1.0f, 0.0f, 0.0f}, 110.0f);
    }

    carry();

    EXPECT_NEAR(volume() / standing, 1.0, 0.05);
}

TEST_F(FleshJointsTest, LieOnTheBonesAroundThem) {
    const FleshJoints& flesh = m_space.flesh();

    float whole = 0.0f;
    for (std::size_t bone = 0; bone < flesh.first(); ++bone) {
        whole += flesh.shareOf(joint("kneeFlesh1.L"), bone);
    }
    float leg = 0.0f;
    for (const std::string name : {"upperleg01.L", "upperleg02.L", "lowerleg01.L", "lowerleg02.L"}) {
        leg += flesh.shareOf(joint("kneeFlesh1.L"), joint(name));
    }

    EXPECT_NEAR(whole, 1.0f, 0.03f);
    EXPECT_GT(leg, 0.95f);
    EXPECT_EQ(flesh.shareOf(joint("head"), joint("head")), 1.0f);
    EXPECT_EQ(flesh.shareOf(joint("head"), joint("jaw")), 0.0f);
}

TEST_F(FleshJointsTest, AreRefusedForARigTheyDoNotFit) {
    EXPECT_EQ(FleshJoints::create(Testing::bodyFile(), m_space.jointParents().first(20)), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
