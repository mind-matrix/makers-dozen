#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/MotionRecorder.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

/// Someone with bare skin on the arms and nothing else, and what the recorder makes of it.
class MotionRecorderTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        s_character = new Export::Character(recorded());
    }
    static void TearDownTestSuite() {
        delete std::exchange(s_character, nullptr);
    }

    [[nodiscard]] static const Export::Clip& clip(const std::string& name) {
        return *std::ranges::find(s_character->m_clips, name, &Export::Clip::m_name);
    }

    static Export::Character* s_character;
    const std::unique_ptr<ArrayFile> m_file = ArrayFile::create(Testing::readData("motion.mdca"));
    const std::unique_ptr<MotionLibrary> m_library = MotionLibrary::create(*m_file, Testing::bodySpace().jointCount());

private:
    [[nodiscard]] static Export::Character recorded() {
        const BodySpace& space = Testing::bodySpace();
        const std::unique_ptr<MotionLibrary> library = MotionLibrary::create(Testing::motionFile(), space.jointCount());
        const std::unique_ptr<SoftMotion> soft = SoftMotion::create(Testing::bodyFile(), space);
        const BodyShape body = space.shape({});
        soft->shape(body, 1.0f);
        soft->dress(body, std::vector<bool>(body.m_surface.m_positions.size(), false), {});
        std::vector<bool> isLeftOut;
        std::vector<std::uint8_t> muscles;
        std::vector<std::array<float, 2>> follows;
        const std::vector<std::string> names = Testing::bodyFile().lines("muscles");
        const Vec3 elbow = body.m_joints[*space.findJoint("lowerarm01.L")];
        const Vec3 shoulder = body.m_joints[*space.findJoint("upperarm01.L")];
        const auto biceps = static_cast<std::uint8_t>(std::ranges::find(names, "biceps.L") - names.begin());
        const Vec3 middle = (elbow + shoulder) * 0.5f;
        for (const Vec3& point : body.m_surface.m_positions) {
            const float away = length(point - middle) / length(elbow - shoulder);
            isLeftOut.push_back(away > 0.8f);
            muscles.push_back(biceps);
            follows.push_back({std::clamp(1.0f - 2.0f * away, 0.0f, 1.0f), 0.0f});
        }
        std::vector<MovingPart> parts;
        parts.push_back(skinPart(
            {.m_surface = &space.surface(), .m_shape = &body.m_surface, .m_isLeftOut = &isLeftOut},
            {names, muscles, follows},
            space.flesh().first()));
        parts.front().m_mesh.m_name = "arm";
        const RecordedCharacter character{.m_body = &body};
        const std::unique_ptr<MotionRecorder> recorder =
            MotionRecorder::create(space, *library, character, *soft, std::move(parts));
        float progress = 0.0f;
        while (recorder->step()) {
            EXPECT_GE(recorder->progress(), progress);
            progress = recorder->progress();
        }
        EXPECT_FLOAT_EQ(recorder->progress(), 1.0f);
        RecordedMotion motion = recorder->finish();
        EXPECT_EQ(motion.m_moments.m_joints, motion.m_joints.size());
        EXPECT_GT(motion.m_moments.count(), library->clipCount());
        return {
            .m_name = "Someone",
            .m_joints = std::move(motion.m_joints),
            .m_materials = {{.m_name = "skin"}},
            .m_levels = {{.m_meshes = std::move(motion.m_meshes)}},
            .m_clips = std::move(motion.m_clips)};
    }
};

Export::Character* MotionRecorderTest::s_character = nullptr;

TEST_F(MotionRecorderTest, MakesACompleteCharacter) {
    EXPECT_TRUE(isComplete(*s_character));
    EXPECT_EQ(s_character->m_levels.front().m_meshes.size(), 1u);
}

TEST_F(MotionRecorderTest, KeepsEveryClipAsLongAsItIs) {
    ASSERT_EQ(s_character->m_clips.size(), m_library->clipCount());
    for (std::size_t index = 0; index < m_library->clipCount(); ++index) {
        const std::string name(m_library->clipName(index));
        const Export::Clip& kept = clip(name);
        EXPECT_NEAR(kept.m_seconds, m_library->duration(index), 1.0f / 30.0f) << kept.m_name;
        EXPECT_EQ(kept.m_loops, m_library->loops(index)) << kept.m_name;
        EXPECT_FALSE(kept.m_tracks.empty()) << kept.m_name;
    }
}

TEST_F(MotionRecorderTest, EndsLoopsWhereTheyStart) {
    for (const char* name : {"idle", "walk", "run"}) {
        for (const Export::Track& track : clip(name).m_tracks) {
            const std::vector<float>& turns = track.m_turn.m_values;
            if (turns.size() < 8) {
                continue;
            }
            float likeness = 0.0f;
            for (std::size_t axis = 0; axis < 4; ++axis) {
                likeness += turns[axis] * turns[turns.size() - 4 + axis];
            }
            EXPECT_GT(std::abs(likeness), 0.9999f) << name << " " << track.m_joint;
        }
    }
}

TEST_F(MotionRecorderTest, TellsHowFastTheCharacterGoes) {
    EXPECT_NEAR(clip("idle").m_speed, 0.0f, 0.05f);
    EXPECT_GT(clip("walk").m_speed, 0.7f);
    EXPECT_GT(clip("run").m_speed, clip("walk").m_speed);
}

TEST_F(MotionRecorderTest, HasTheJointsOfTheBodyAndOneForTheMuscle) {
    const std::vector<Export::Joint>& joints = s_character->m_joints;

    ASSERT_EQ(joints.size(), Testing::bodySpace().jointCount() + 1);
    EXPECT_EQ(joints.back().m_name, "muscle_biceps.L");
    EXPECT_EQ(joints.back().m_kind, Export::JointKind::MUSCLE);
    for (std::size_t joint = 1; joint < joints.size(); ++joint) {
        ASSERT_TRUE(joints[joint].m_parent.has_value()) << joint;
        EXPECT_LT(*joints[joint].m_parent, joint);
    }
}

TEST_F(MotionRecorderTest, SwellsTheMuscleInAPunch) {
    const std::size_t biceps = s_character->m_joints.size() - 1;
    const std::vector<Export::Track>& tracks = clip("punch").m_tracks;

    const auto track = std::ranges::find(tracks, biceps, &Export::Track::m_joint);

    ASSERT_NE(track, tracks.end());
    ASSERT_GT(track->m_size.keys(), 1u);
    EXPECT_GT(*std::ranges::max_element(track->m_size.m_values), 1.01f);
}

TEST_F(MotionRecorderTest, LetsTheSkinFollowTheMuscleWhereItBulges) {
    const auto biceps = static_cast<std::uint16_t>(s_character->m_joints.size() - 1);
    std::size_t followers = 0;
    for (const Export::Influences& influences : s_character->m_levels.front().m_meshes.front().m_influences) {
        for (std::size_t slot = 0; slot < Export::MOST_INFLUENCES; ++slot) {
            followers += influences.m_joints[slot] == biceps && influences.m_weights[slot] > 0.3f ? 1u : 0u;
        }
    }

    EXPECT_GT(followers, 20u);
}

}  // namespace
}  // namespace MakersDozen::Creator
