#include <gtest/gtest.h>

#include <numbers>
#include <string>
#include <string_view>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/KeyedClip.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Vec3d;
using Test::aboutZ;
using Test::expectNear;

constexpr double QUARTER_TURN = std::numbers::pi / 2.0;
constexpr double POSITION_TOLERANCE = 1e-9;

std::string oneSecond(std::string_view bones, std::string_view root = "[0, 0, 0]") {
    return R"({"formatVersion": 1, "name": "reach", "frameSeconds": 0.05,
               "provenance": {"source": "MakersDozen", "take": "hand keyed", "licence": "MIT",
                              "attribution": "MakersDozen authors"},
               "keys": [{"time": 0}, {"time": 1, "root": )" +
           std::string(root) + R"(, "bones": )" + std::string(bones) + "}]}";
}

class KeyedClipTest : public Test::ClipFixture {
protected:
    [[nodiscard]] MotionClip sampled(const std::string& text) const {
        const auto keyed = parseKeyedClipJson(text);
        EXPECT_TRUE(keyed) << (keyed ? "" : keyed.error().m_message);
        if (!keyed) {
            return {};
        }
        const auto clip = sampleKeyedClip(keyed.value(), m_canonical);
        EXPECT_TRUE(clip) << (clip ? "" : clip.error().m_message);
        return clip ? clip.value() : MotionClip{};
    }

    [[nodiscard]] Vec3d restHead(std::string_view name) const {
        return m_rest[bone(name)].translation;
    }

    [[nodiscard]] Vec3d head(const MotionClip& clip, std::size_t frame, std::string_view name) const {
        return clipWorldPose(clip, frame)[bone(name)].translation;
    }

    void expectRefused(const std::string& text, std::string_view reason) const {
        const auto keyed = parseKeyedClipJson(text);
        ASSERT_FALSE(keyed) << reason;
        EXPECT_EQ(keyed.error().m_code, Common::ToolErrorCode::INVALID_DATA) << reason;
    }
};

TEST_F(KeyedClipTest, ReadsTheKeysAndTheirTurns) {
    const auto keyed = parseKeyedClipJson(oneSecond(R"({"upperarm01.L": [["z", 90], ["x", -10.5]]})", "[0, 0.1, 0]"));

    ASSERT_TRUE(keyed) << keyed.error().m_message;
    EXPECT_EQ(keyed.value().m_name, "reach");
    EXPECT_EQ(keyed.value().m_frameSeconds, 0.05);
    EXPECT_EQ(keyed.value().m_provenance.m_licence, "MIT");
    ASSERT_EQ(keyed.value().m_keys.size(), 2u);
    const ClipKey& key = keyed.value().m_keys[1];
    EXPECT_EQ(key.m_time, 1.0);
    expectNear(key.m_root, Vec3d{0.0, 0.1, 0.0});
    const std::vector<BoneTurn>& turns = key.m_bones.at("upperarm01.L");
    ASSERT_EQ(turns.size(), 2u);
    EXPECT_EQ(turns[0].m_axis, TurnAxis::Z);
    EXPECT_EQ(turns[0].m_degrees, 90.0);
    EXPECT_EQ(turns[1].m_axis, TurnAxis::X);
    EXPECT_EQ(turns[1].m_degrees, -10.5);
}

TEST_F(KeyedClipTest, SamplesEveryFrameFromTheFirstKeyToTheLast) {
    const MotionClip clip = sampled(oneSecond("{}"));

    EXPECT_EQ(frameCount(clip), 21u);
    EXPECT_EQ(clip.m_name, "reach");
    EXPECT_EQ(clip.m_provenance.m_source, "MakersDozen");
    EXPECT_EQ(clip.m_skeleton.m_names, m_canonical.m_names);
}

TEST_F(KeyedClipTest, AKeyedTurnIsReachedAtItsKey) {
    const MotionClip clip = sampled(oneSecond(R"({"upperarm01.L": [["z", 90]]})"));

    const Vec3d shoulder = restHead("upperarm01.L");
    expectNear(head(clip, 0, "lowerarm01.L"), restHead("lowerarm01.L"), POSITION_TOLERANCE);
    expectNear(
        head(clip, 20, "lowerarm01.L"),
        shoulder + aboutZ(QUARTER_TURN) * (restHead("lowerarm01.L") - shoulder),
        POSITION_TOLERANCE);
}

TEST_F(KeyedClipTest, AChildsTurnIsCarriedByItsParents) {
    const MotionClip clip = sampled(oneSecond(R"({"upperarm01.L": [["z", 90]], "lowerarm01.L": [["z", 90]]})"));

    const Vec3d shoulder = restHead("upperarm01.L");
    const Vec3d elbow = shoulder + aboutZ(QUARTER_TURN) * (restHead("lowerarm01.L") - shoulder);
    expectNear(
        head(clip, 20, "wrist.L"),
        elbow + aboutZ(2.0 * QUARTER_TURN) * (restHead("wrist.L") - restHead("lowerarm01.L")),
        POSITION_TOLERANCE);
}

TEST_F(KeyedClipTest, TurnsEaseInAndOutBetweenKeys) {
    const MotionClip clip = sampled(oneSecond(R"({"upperarm01.L": [["z", 90]]})"));

    const Vec3d shoulder = restHead("upperarm01.L");
    const Vec3d elbow = restHead("lowerarm01.L") - shoulder;
    expectNear(head(clip, 10, "lowerarm01.L"), shoulder + aboutZ(0.5 * QUARTER_TURN) * elbow, POSITION_TOLERANCE);
    expectNear(head(clip, 5, "lowerarm01.L"), shoulder + aboutZ(0.15625 * QUARTER_TURN) * elbow, POSITION_TOLERANCE);
}

TEST_F(KeyedClipTest, TheRootMovesByItsOffset) {
    const MotionClip clip = sampled(oneSecond("{}", "[0.1, -0.05, 0.2]"));

    expectNear(clip.m_rootPositions.front(), restHead("root"), POSITION_TOLERANCE);
    expectNear(clip.m_rootPositions.back(), restHead("root") + Vec3d{0.1, -0.05, 0.2}, POSITION_TOLERANCE);
}

TEST_F(KeyedClipTest, FeetThatHoldStillTouchTheGround) {
    const MotionClip clip = sampled(oneSecond(R"({"upperarm01.L": [["z", 90]]})"));

    ASSERT_EQ(clip.m_contacts.size(), frameCount(clip));
    for (const auto& contacts : clip.m_contacts) {
        EXPECT_EQ(contacts, (std::array<bool, FOOT_POINT_COUNT>{true, true, true, true}));
    }
}

TEST_F(KeyedClipTest, RefusesABoneTheSkeletonLacks) {
    const auto keyed = parseKeyedClipJson(oneSecond(R"({"upperarm02.L": [["z", 90]]})"));
    ASSERT_TRUE(keyed) << keyed.error().m_message;

    const auto clip = sampleKeyedClip(keyed.value(), m_canonical);

    ASSERT_FALSE(clip);
    EXPECT_EQ(clip.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST_F(KeyedClipTest, RefusesMalformedClips) {
    const std::string provenance = R"("provenance": {"source": "MakersDozen", "licence": "MIT"})";
    expectRefused("[]", "not an object");
    expectRefused(
        R"({"formatVersion": 2, "name": "a", )" + provenance + R"(, "keys": [{"time": 0}, {"time": 1}]})", "version");
    expectRefused(R"({"formatVersion": 1, )" + provenance + R"(, "keys": [{"time": 0}, {"time": 1}]})", "no name");
    expectRefused(R"({"formatVersion": 1, "name": "a", "keys": [{"time": 0}, {"time": 1}]})", "no provenance");
    expectRefused(
        R"({"formatVersion": 1, "name": "a", "provenance": {"source": "MakersDozen"},
                      "keys": [{"time": 0}, {"time": 1}]})",
        "no licence");
    expectRefused(R"({"formatVersion": 1, "name": "a", )" + provenance + R"(, "keys": [{"time": 0}]})", "one key");
    expectRefused(
        R"({"formatVersion": 1, "name": "a", )" + provenance + R"(, "keys": [{"time": 0.5}, {"time": 1}]})",
        "late first key");
    expectRefused(
        R"({"formatVersion": 1, "name": "a", )" + provenance + R"(, "keys": [{"time": 0}, {"time": 0}]})",
        "keys out of order");
    expectRefused(
        R"({"formatVersion": 1, "name": "a", )" + provenance + R"(, "keys": [{"time": 0}, {"time": 61}]})", "too long");
    expectRefused(
        R"({"formatVersion": 1, "name": "a", "frameSeconds": 0, )" + provenance +
            R"(, "keys": [{"time": 0}, {"time": 1}]})",
        "frame time");
    expectRefused(oneSecond(R"({"head": [["w", 10]]})"), "axis");
    expectRefused(oneSecond(R"({"head": [["x"]]})"), "turn without degrees");
    expectRefused(oneSecond(R"({"head": []})"), "no turns");
    expectRefused(oneSecond("{}", "[0, 1]"), "root of two numbers");
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
