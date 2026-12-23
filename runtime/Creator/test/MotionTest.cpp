#include <gtest/gtest.h>

#include <cmath>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Motion.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;

[[nodiscard]] float likeness(const Quat& a, const Quat& b) {
    return std::abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
}

class MotionLibraryTest : public ::testing::Test {
protected:
    const std::unique_ptr<ArrayFile> m_file = ArrayFile::create(Testing::readData("motion.mdca"));
    const std::unique_ptr<MotionLibrary> m_library = MotionLibrary::create(*m_file, Testing::bodySpace().jointCount());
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

TEST_F(MotionLibraryTest, LoopsWithoutAJump) {
    ASSERT_NE(m_library, nullptr);
    for (const char* name : {"idle", "walk", "run"}) {
        const std::size_t clip = m_library->findClip(name).value();
        const float end = m_library->duration(clip);
        MotionSample before;
        MotionSample after;
        m_library->sample(clip, end - 0.004f, true, before);
        m_library->sample(clip, end + 0.004f, true, after);

        ASSERT_EQ(before.m_turns.size(), m_library->joints().size());
        for (std::size_t joint = 0; joint < before.m_turns.size(); ++joint) {
            EXPECT_GT(likeness(before.m_turns[joint], after.m_turns[joint]), 0.995f) << name << " " << joint;
        }
        EXPECT_LT(length(before.m_pelvis - after.m_pelvis), 0.02f) << name;
    }
}

TEST_F(MotionLibraryTest, HoldsTheEndOfAClipThatDoesNotLoop) {
    ASSERT_NE(m_library, nullptr);
    const std::size_t clip = m_library->findClip("kick").value();
    MotionSample end;
    MotionSample later;
    m_library->sample(clip, m_library->duration(clip), false, end);
    m_library->sample(clip, m_library->duration(clip) + 5.0f, false, later);

    EXPECT_GT(likeness(end.m_turns.front(), later.m_turns.front()), 0.9999f);
}

TEST_F(MotionLibraryTest, BlendsFromOneMomentToAnother) {
    ASSERT_NE(m_library, nullptr);
    MotionSample from;
    MotionSample to;
    m_library->sample(m_library->findClip("idle").value(), 0.0f, true, from);
    m_library->sample(m_library->findClip("run").value(), 0.2f, true, to);
    MotionSample all = from;
    MotionSample none = from;

    blend(all, to, 1.0f);
    blend(none, to, 0.0f);

    for (std::size_t joint = 0; joint < from.m_turns.size(); ++joint) {
        EXPECT_GT(likeness(all.m_turns[joint], to.m_turns[joint]), 0.9999f);
        EXPECT_GT(likeness(none.m_turns[joint], from.m_turns[joint]), 0.9999f);
    }
}

TEST_F(MotionLibraryTest, RefusesAnotherRig) {
    EXPECT_EQ(MotionLibrary::create(*m_file, 3), nullptr);
    EXPECT_EQ(MotionLibrary::create(Testing::bodyFile(), Testing::bodySpace().jointCount()), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
