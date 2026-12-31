#include <gtest/gtest.h>

#include <cmath>
#include <map>
#include <memory>
#include <numbers>
#include <string>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Motion/MotionSource.h"
#include "MakersDozen/Tools/Motion/Retarget.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::ToolErrorCode;
using Common::Vec3d;

constexpr double TOLERANCE = 1e-9;

void expectNear(const Vec3d& actual, const Vec3d& expected, double tolerance = TOLERANCE) {
    EXPECT_NEAR(actual.x, expected.x, tolerance);
    EXPECT_NEAR(actual.y, expected.y, tolerance);
    EXPECT_NEAR(actual.z, expected.z, tolerance);
}

/// A glTF point written in the test source's axes (Z up, -Y forward, so glTF's (x, y, z) is the source's (x, -z, y))
/// and centimetres.
Vec3d toSource(const Vec3d& gltf) {
    return Vec3d{gltf.x, -gltf.z, gltf.y} * 100.0;
}

/// A source whose skeleton is the canonical one written in Z-up centimetres, joint "src_<bone>" for each bone.
class RetargetTest : public ::testing::Test {
protected:
    void SetUp() override {
        auto model = Character::AnnyModel::create(MD_TEST_ANNY_MODEL);
        ASSERT_TRUE(model) << model.error().m_message;
        auto canonical = canonicalSkeleton(*model.value());
        ASSERT_TRUE(canonical) << canonical.error().m_message;
        m_canonical = std::move(canonical).value();
        m_rest = clipRestWorldPose(m_canonical);
        std::string bones;
        for (std::size_t bone = 0; bone < m_canonical.m_names.size(); ++bone) {
            const std::int32_t parent = m_canonical.m_parents[bone];
            const Vec3d parentPosition = parent < 0 ? Vec3d{} : m_rest[static_cast<std::size_t>(parent)].translation;
            m_skeleton.m_names.push_back("src_" + m_canonical.m_names[bone]);
            m_skeleton.m_parents.push_back(parent);
            m_skeleton.m_offsets.push_back(toSource(m_rest[bone].translation - parentPosition));
            bones += (bone == 0 ? "" : ", ") +
                     ("\"" + m_canonical.m_names[bone] + "\": \"src_" + m_canonical.m_names[bone] + "\"");
        }
        auto source = parseMotionSource(
            R"({"formatVersion": 2, "id": "test", "licence": "CC0-1.0", "terms": "release", "format": "bvh", "metresPerUnit": 0.01,
                "up": "+z", "forward": "-y", "bones": {)" +
            bones + "}}");
        ASSERT_TRUE(source) << source.error().m_message;
        m_source = std::move(source).value();
    }

    /// A take of `skeleton` holding its rest pose but for `rotations` (joint name to local rotation, in the source's
    /// axes) and the root moved by `rootMove` (source units).
    static MotionTake take(
        const SourceSkeleton& skeleton,
        const std::map<std::string, Mat3d>& rotations = {},
        const Vec3d& rootMove = {}) {
        MotionTake result{skeleton, 1.0 / 120.0, {}};
        for (std::size_t joint = 0; joint < skeleton.m_names.size(); ++joint) {
            const auto found = rotations.find(skeleton.m_names[joint]);
            result.m_poses.push_back(RigidTransform{
                found == rotations.end() ? Mat3d{} : found->second,
                skeleton.m_offsets[joint] + (joint == 0 ? rootMove : Vec3d{})});
        }
        return result;
    }

    Vec3d position(const MotionClip& clip, std::string_view bone) const {
        return clipWorldPose(clip, 0)[findBone(m_canonical, bone).value()].translation;
    }

    Vec3d restPosition(std::string_view bone) const {
        return m_rest[findBone(m_canonical, bone).value()].translation;
    }

    ClipSkeleton m_canonical;
    std::vector<RigidTransform> m_rest;
    SourceSkeleton m_skeleton;
    MotionSource m_source;
};

TEST_F(RetargetTest, ASourceAtRestInTheSamePoseGivesTheCanonicalRestPose) {
    const auto clip = retargetTake(take(m_skeleton), m_source, m_canonical, "rest");
    ASSERT_TRUE(clip) << clip.error().m_message;
    ASSERT_EQ(frameCount(clip.value()), 1u);
    const auto world = clipWorldPose(clip.value(), 0);
    for (std::size_t bone = 0; bone < world.size(); ++bone) {
        SCOPED_TRACE(m_canonical.m_names[bone]);
        expectNear(world[bone].translation, m_rest[bone].translation);
    }
    EXPECT_EQ(clip.value().m_provenance.m_source, "test");
    EXPECT_EQ(clip.value().m_provenance.m_licence, "CC0-1.0");
}

TEST_F(RetargetTest, AJointsRotationTurnsTheBoneAboutTheSameAxisInGltf) {
    // 90 degrees about the source's Y axis, which is glTF's -Z: in glTF it carries (x, y, z) to (y, -x, z).
    const Mat3d bend = Common::fromColumns({0.0, 0.0, -1.0}, {0.0, 1.0, 0.0}, {1.0, 0.0, 0.0});
    const auto clip = retargetTake(take(m_skeleton, {{"src_lowerleg01.L", bend}}), m_source, m_canonical, "kick");
    ASSERT_TRUE(clip) << clip.error().m_message;
    const Vec3d shin = restPosition("foot.L") - restPosition("lowerleg01.L");
    expectNear(position(clip.value(), "foot.L"), restPosition("lowerleg01.L") + Vec3d{shin.y, -shin.x, shin.z});
    expectNear(position(clip.value(), "foot.R"), restPosition("foot.R"));
}

TEST_F(RetargetTest, BonesLineUpWithASourceRestPoseThatDiffers) {
    // A source standing with its left arm straight out to the side (a T-pose).
    SourceSkeleton tPose = m_skeleton;
    const auto armLength = [&](std::string_view from, std::string_view to) {
        return Common::length(restPosition(to) - restPosition(from));
    };
    const std::size_t lowerArm = findJoint(tPose, "src_lowerarm01.L").value();
    const std::size_t lowerArmTwist = findJoint(tPose, "src_lowerarm02.L").value_or(lowerArm);
    ASSERT_EQ(lowerArmTwist, lowerArm) << "the clip keeps no forearm twist bone";
    tPose.m_offsets[lowerArm] = toSource(Vec3d{armLength("upperarm01.L", "lowerarm01.L"), 0.0, 0.0});
    const std::size_t wrist = findJoint(tPose, "src_wrist.L").value();
    tPose.m_offsets[wrist] = toSource(Vec3d{armLength("lowerarm01.L", "wrist.L"), 0.0, 0.0});
    const auto clip = retargetTake(take(tPose), m_source, m_canonical, "t-pose");
    ASSERT_TRUE(clip) << clip.error().m_message;
    const Vec3d shoulder = position(clip.value(), "upperarm01.L");
    const Vec3d elbow = position(clip.value(), "lowerarm01.L");
    expectNear(elbow, shoulder + Vec3d{armLength("upperarm01.L", "lowerarm01.L"), 0.0, 0.0});
    expectNear(position(clip.value(), "wrist.L"), elbow + Vec3d{armLength("lowerarm01.L", "wrist.L"), 0.0, 0.0});
    const auto world = clipWorldPose(clip.value(), 0);
    const auto handFromForearm = [&](const std::vector<RigidTransform>& pose) {
        const std::size_t forearm = findBone(m_canonical, "lowerarm01.L").value();
        const std::size_t hand = findBone(m_canonical, "wrist.L").value();
        return Common::transpose(pose[forearm].rotation) * pose[hand].rotation;
    };
    for (const Vec3d& way : {Vec3d{1.0, 0.0, 0.0}, Vec3d{0.0, 1.0, 0.0}}) {
        expectNear(handFromForearm(world) * way, handFromForearm(m_rest) * way);
    }
}

TEST_F(RetargetTest, ALevelFootStaysFlatOnASourceWithHigherAnklesAndTurnsOut) {
    // The source's ankle is 5 cm further above its toes and its foot points 30 degrees out, to +X.
    SourceSkeleton tall = m_skeleton;
    const Vec3d foot = restPosition("toe2-1.L") - restPosition("foot.L");
    const double length = std::hypot(foot.x, foot.z);
    const double out = std::numbers::pi / 6.0;
    const Vec3d turned = Vec3d{length * std::sin(out), foot.y, length * std::cos(out)};
    tall.m_offsets[findJoint(tall, "src_toe2-1.L").value()] = toSource(turned - Vec3d{0.0, 0.05, 0.0});
    for (BoneMapEntry& entry : m_source.m_bones) {
        entry.m_rest = entry.m_target == "foot.L" ? RestMatch::LEVEL : RestMatch::AIM;
    }
    const auto clip = retargetTake(take(tall), m_source, m_canonical, "stand");
    ASSERT_TRUE(clip) << clip.error().m_message;
    expectNear(position(clip.value(), "toe2-1.L") - position(clip.value(), "foot.L"), turned);
}

TEST_F(RetargetTest, ABoneThatRestsTheSameTakesOnlyTheSourcesTurns) {
    // The source's collar bone starts lower, so that it points up at rest.
    SourceSkeleton other = m_skeleton;
    const std::size_t shoulder = findJoint(other, "src_upperarm01.L").value();
    other.m_offsets[shoulder] = other.m_offsets[shoulder] + toSource(Vec3d{0.0, 0.08, 0.0});
    for (BoneMapEntry& entry : m_source.m_bones) {
        entry.m_rest = entry.m_target == "clavicle.L" ? RestMatch::SAME : RestMatch::AIM;
    }
    const auto clip = retargetTake(take(other), m_source, m_canonical, "stand");
    ASSERT_TRUE(clip) << clip.error().m_message;
    expectNear(position(clip.value(), "upperarm01.L"), restPosition("upperarm01.L"));
}

TEST_F(RetargetTest, TheRootsPathScalesWithTheHipHeights) {
    // A source twice the canonical size: a step of its 1 m is half a metre on the canonical legs.
    SourceSkeleton giant = m_skeleton;
    for (Vec3d& offset : giant.m_offsets) {
        offset = offset * 2.0;
    }
    const auto clip =
        retargetTake(take(giant, {}, toSource(Vec3d{0.0, 0.0, 0.5}) * 2.0), m_source, m_canonical, "step");
    ASSERT_TRUE(clip) << clip.error().m_message;
    expectNear(clip.value().m_rootPositions[0], restPosition("root") + Vec3d{0.0, 0.0, 0.5});
}

TEST_F(RetargetTest, RefusesAMapThatLeavesOutTheRoot) {
    MotionSource source = m_source;
    std::erase_if(source.m_bones, [](const BoneMapEntry& entry) { return entry.m_target == "root"; });
    const auto clip = retargetTake(take(m_skeleton), source, m_canonical, "rootless");
    ASSERT_FALSE(clip);
    EXPECT_EQ(clip.error().m_code, ToolErrorCode::INVALID_ARGUMENT);
}

TEST_F(RetargetTest, RefusesAJointTheTakeDoesNotHave) {
    MotionSource source = m_source;
    source.m_bones[1].m_source = "nowhere";
    const auto clip = retargetTake(take(m_skeleton), source, m_canonical, "missing");
    ASSERT_FALSE(clip);
    EXPECT_EQ(clip.error().m_code, ToolErrorCode::INVALID_ARGUMENT);
}

TEST_F(RetargetTest, RefusesABoneTheCanonicalSkeletonDoesNotHave) {
    MotionSource source = m_source;
    source.m_bones.push_back(BoneMapEntry{"tail", "src_root", std::nullopt});
    const auto clip = retargetTake(take(m_skeleton), source, m_canonical, "tail");
    ASSERT_FALSE(clip);
    EXPECT_EQ(clip.error().m_code, ToolErrorCode::INVALID_ARGUMENT);
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
