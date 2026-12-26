#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ArrayFileBuilder.h"
#include "CreatorTestData.h"
#include "MakersDozen/Creator/Motion.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Animation::Pose;
using Junk::Core::Quat;

[[nodiscard]] float likeness(const Quat& a, const Quat& b) {
    return std::abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
}

/// The file of a clip of one second in which the right elbow bends by a right angle and straightens again.
[[nodiscard]] std::unique_ptr<ArrayFile> clipFile(std::string_view name) {
    constexpr std::size_t FRAMES = 31;
    const auto elbow = static_cast<std::uint16_t>(Testing::bodySpace().findJoint("lowerarm01.R").value());
    std::vector<std::int16_t> turns;
    for (std::size_t frame = 0; frame < FRAMES; ++frame) {
        const float share = 1.0f - std::abs(static_cast<float>(frame) / 15.0f - 1.0f);
        const float half = share * std::numbers::pi_v<float> / 4.0f;
        for (const float part : {0.0f, std::sin(half), 0.0f, std::cos(half)}) {
            turns.push_back(static_cast<std::int16_t>(std::lround(part * 32767.0f)));
        }
    }
    const std::string clip(name);
    return Testing::ArrayFileBuilder()
        .addText("clips", clip)
        .add("rate", std::vector{30.0f})
        .add("loops", std::vector<std::uint8_t>{0})
        .add("joints", std::vector{elbow})
        .add(clip + "Turns", turns)
        .add(clip + "EventTimes", std::vector{0.5f})
        .addText(clip + "Events", "atTheTop\tright")
        .build();
}

class MotionLibraryTest : public ::testing::Test {
protected:
    const std::unique_ptr<ArrayFile> m_file = ArrayFile::create(Testing::readData("motion.mdca"));
    const std::unique_ptr<MotionLibrary> m_library = MotionLibrary::create(*m_file, Testing::bodySpace());
};

TEST_F(MotionLibraryTest, HasTheClipsTheApplicationOffers) {
    ASSERT_NE(m_library, nullptr);
    for (const char* name : {"idle", "walk", "run", "wave", "clap", "jump", "punch", "kick"}) {
        const std::optional<std::size_t> clip = m_library->findClip(name);
        ASSERT_TRUE(clip.has_value()) << name;
        EXPECT_EQ(m_library->clipName(*clip), name);
        EXPECT_GT(m_library->duration(*clip), 0.3f) << name;
    }
    EXPECT_FALSE(m_library->findClip("fly").has_value());
}

TEST_F(MotionLibraryTest, KnowsWhichClipsGoOnAndOn) {
    ASSERT_NE(m_library, nullptr);
    for (const char* name : {"idle", "walk", "run"}) {
        EXPECT_TRUE(m_library->loops(m_library->findClip(name).value())) << name;
    }
    for (const char* name : {"wave", "clap", "jump", "punch", "kick"}) {
        EXPECT_FALSE(m_library->loops(m_library->findClip(name).value())) << name;
    }
}

TEST_F(MotionLibraryTest, LoopsWithoutAJump) {
    ASSERT_NE(m_library, nullptr);
    for (const char* name : {"idle", "walk", "run"}) {
        const std::size_t clip = m_library->findClip(name).value();
        const float end = m_library->duration(clip);
        Pose before;
        Pose after;
        m_library->sample(clip, end - 0.004f, true, before);
        m_library->sample(clip, end + 0.004f, true, after);

        for (std::size_t joint = 0; joint < m_library->rig().m_joints; ++joint) {
            EXPECT_GT(likeness(before[joint].rotation, after[joint].rotation), 0.995f) << name << " " << joint;
        }
        EXPECT_LT(length(before[0].translation - after[0].translation), 0.02f) << name;
    }
}

TEST_F(MotionLibraryTest, HoldsTheEndOfAClipThatDoesNotLoop) {
    ASSERT_NE(m_library, nullptr);
    const std::size_t clip = m_library->findClip("kick").value();
    Pose end;
    Pose later;
    m_library->sample(clip, m_library->duration(clip), false, end);
    m_library->sample(clip, m_library->duration(clip) + 5.0f, false, later);

    EXPECT_EQ(end, later);
}

TEST_F(MotionLibraryTest, KnowsWhichMusclesAMotionTakes) {
    ASSERT_NE(m_library, nullptr);
    const std::span<const std::string> muscles = Testing::bodySpace().muscleNames();
    const auto hardest = [&](const char* clip, const std::string& muscle) {
        const std::size_t index = m_library->findClip(clip).value();
        const auto place = static_cast<std::size_t>(std::ranges::find(muscles, muscle) - muscles.begin());
        float most = 0.0f;
        Pose pose;
        for (float time = 0.0f; time < m_library->duration(index); time += 0.02f) {
            m_library->sample(index, time, false, pose);
            most = std::max(most, pose.at(m_library->rig().m_muscles + place).translation.x);
        }
        return most;
    };

    EXPECT_GT(hardest("walk", "calf.L"), hardest("idle", "calf.L") + 0.1f);
    EXPECT_GT(hardest("run", "quadriceps.R"), hardest("idle", "quadriceps.R") + 0.1f);
    EXPECT_GT(std::max(hardest("punch", "triceps.L"), hardest("punch", "triceps.R")), 0.5f);
    EXPECT_LT(hardest("idle", "triceps.L"), 0.3f);
}

TEST_F(MotionLibraryTest, TellsAnArmFromTheRestOfTheBody) {
    ASSERT_NE(m_library, nullptr);
    const BodySpace& space = Testing::bodySpace();
    const auto arm = m_library->partFrom("clavicle.R");
    ASSERT_NE(arm, nullptr);
    const auto weightOf = [&](const char* joint) { return arm->m_weights.at(space.findJoint(joint).value()); };
    const auto weightOfMuscle = [&](const char* name) {
        const auto place = std::ranges::find(space.muscleNames(), name) - space.muscleNames().begin();
        return arm->m_weights.at(m_library->rig().m_muscles + static_cast<std::size_t>(place));
    };

    EXPECT_EQ(arm->m_weights.size(), m_library->rig().m_nodes.m_parents.size());
    EXPECT_EQ(weightOf("clavicle.R"), 1.0f);
    EXPECT_EQ(weightOf("finger2-3.R"), 1.0f);
    EXPECT_EQ(weightOf("clavicle.L"), 0.0f);
    EXPECT_EQ(weightOf("spine01"), 0.0f);
    EXPECT_EQ(weightOfMuscle("biceps.R"), 1.0f);
    EXPECT_EQ(weightOfMuscle("biceps.L"), 0.0f);
    EXPECT_EQ(m_library->partFrom("tail"), nullptr);
}

TEST_F(MotionLibraryTest, AddsTheClipsOfAnotherFile) {
    ASSERT_NE(m_library, nullptr);
    const std::unique_ptr<ArrayFile> added = clipFile("salute");
    ASSERT_NE(added, nullptr);
    const std::size_t before = m_library->clipCount();

    ASSERT_TRUE(m_library->add(*added));

    EXPECT_EQ(m_library->clipCount(), before + 1);
    const std::size_t clip = m_library->findClip("salute").value();
    EXPECT_FALSE(m_library->loops(clip));
    EXPECT_NEAR(m_library->duration(clip), 1.0f, 1.0e-5f);
    const auto elbow = static_cast<std::uint32_t>(Testing::bodySpace().findJoint("lowerarm01.R").value());
    EXPECT_TRUE(m_library->moves(clip, elbow));
    EXPECT_FALSE(m_library->moves(clip, 0));
    const std::vector<Junk::Animation::ClipEvent>& events = m_library->clips()->at(clip).m_events;
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].m_name, "atTheTop");
    EXPECT_EQ(events[0].m_payload, "right");
    EXPECT_FLOAT_EQ(events[0].m_time, 0.5f);
}

TEST_F(MotionLibraryTest, MovesOnlyTheMusclesThatAClipNames) {
    ASSERT_NE(m_library, nullptr);
    const std::unique_ptr<ArrayFile> moves = ArrayFile::create(Testing::readData("items/moves.mdca"));
    ASSERT_NE(moves, nullptr);
    ASSERT_TRUE(m_library->add(*moves));
    const std::size_t clip = m_library->findClip("swordHold").value();
    const std::span<const std::uint16_t> named = moves->array<std::uint16_t>("swordHoldMuscles");
    const MotionRig& rig = m_library->rig();
    ASSERT_LT(named.size(), rig.m_muscleCount);
    for (std::uint32_t muscle = 0; muscle < rig.m_muscleCount; ++muscle) {
        const bool isNamed = std::ranges::find(named, muscle) != named.end();
        EXPECT_EQ(m_library->moves(clip, rig.m_muscles + muscle), isNamed) << muscle;
    }
}

TEST_F(MotionLibraryTest, KeepsTheMovesForItemsWithinWhatJointsCanDo) {
    ASSERT_NE(m_library, nullptr);
    const std::unique_ptr<ArrayFile> moves = ArrayFile::create(Testing::readData("items/moves.mdca"));
    ASSERT_NE(moves, nullptr);
    ASSERT_TRUE(m_library->add(*moves));
    Pose pose;
    for (const std::string& name : moves->lines("clips")) {
        const std::size_t clip = m_library->findClip(name).value();
        for (float seconds = 0.0f; seconds < m_library->duration(clip); seconds += 0.1f) {
            m_library->sample(clip, seconds, false, pose);
            EXPECT_LT(m_library->limits().beyond(std::span(pose).first(m_library->rig().m_joints)), 0.02f)
                << name << " at " << seconds;
        }
    }
}

TEST_F(MotionLibraryTest, RefusesAClipOfANameThatIsTaken) {
    ASSERT_NE(m_library, nullptr);
    const std::size_t before = m_library->clipCount();

    EXPECT_FALSE(m_library->add(*clipFile("walk")));

    EXPECT_EQ(m_library->clipCount(), before);
}

TEST_F(MotionLibraryTest, RefusesAFileWithoutClips) {
    EXPECT_EQ(MotionLibrary::create(Testing::bodyFile(), Testing::bodySpace()), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
