#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <numbers>
#include <string_view>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Creator/SoftMotion.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;
constexpr std::size_t NODES = 6;
constexpr float SPACING = 0.05f;

/// A character whose hair is one strand that hangs from the back of its head.
class SoftMotionTest : public testing::Test {
protected:
    void SetUp() override {
        ASSERT_NE(m_soft, nullptr);
        ASSERT_NE(m_animator, nullptr);
        m_animator->setBody(m_body, {}, {});
        m_soft->shape(m_body, 0.5f);
        m_soft->dress(m_body, std::vector<bool>(m_body.m_surface.m_positions.size(), false), {});
        const Vec3 root = m_body.m_joints[m_soft->joints().m_head] + Vec3{0.0f, 0.1f, -0.25f};
        std::vector<Vec3> points;
        for (std::size_t node = 0; node < NODES; ++node) {
            points.push_back(root - Vec3{0.0f, SPACING * static_cast<float>(node), 0.0f});
        }
        std::unique_ptr<HeadSpace> head =
            HeadSpace::create(*ArrayFile::create(Testing::readData("hair/head.mdca")), m_space.surface().surfaceSize());
        ASSERT_NE(head, nullptr);
        head->fit(m_body, 1.0f, 0.0f);
        m_soft->hang(SoftMotion::Hair{
            .m_motion = HairMotion(points, {}, {}, NODES, 0.1f),
            .m_head = std::shared_ptr<const HeadSpace>(std::move(head))});
    }

    /// Moves on for `seconds` and returns how far the tip of the hair has swung.
    Vec3 swing(CharacterPlace& place, const Vec3& velocity, float seconds) {
        for (float passed = 0.0f; passed < seconds; passed += FRAME) {
            place.m_position = place.m_position + velocity * FRAME;
            m_animator->advance(FRAME);
            m_soft->advance(*m_animator, FRAME, place);
        }
        return m_soft->hair()->swung(NODES - 1);
    }

    const BodySpace& m_space = Testing::bodySpace();
    const BodyShape m_body = m_space.shape({});
    const std::unique_ptr<MotionLibrary> m_library = MotionLibrary::create(Testing::motionFile(), m_space);
    const std::unique_ptr<Animator> m_animator = Animator::create(m_space, *m_library);
    const std::unique_ptr<SoftMotion> m_soft = SoftMotion::create(Testing::bodyFile(), m_space);
};

TEST_F(SoftMotionTest, LetsHairStreamAgainstTheWayTheCharacterIsMoved) {
    CharacterPlace place{.m_heading = std::numbers::pi_v<float> / 2.0f, .m_onTheSpot = false};

    const Vec3 swung = swing(place, {7.0f, 0.0f, 0.0f}, 2.0f);

    EXPECT_LT(swung.x, -0.05f);
}

TEST_F(SoftMotionTest, LeavesHairAloneWhereverTheCharacterStands) {
    CharacterPlace near{.m_onTheSpot = false};
    const Vec3 swungNear = swing(near, {}, 2.0f);
    CharacterPlace far{.m_position = {250.0f, 3.0f, -90.0f}, .m_onTheSpot = false};

    const Vec3 swungFar = swing(far, {}, 2.0f);

    EXPECT_LT(length(swungFar - swungNear), 0.01f);
}

TEST_F(SoftMotionTest, SwingsHairWhenTheCharacterTurns) {
    CharacterPlace place{.m_onTheSpot = false};
    static_cast<void>(swing(place, {}, 1.0f));

    float furthest = 0.0f;
    for (int frame = 0; frame < 15; ++frame) {
        place.m_heading += 0.12f;
        furthest = std::max(furthest, length(swing(place, {}, FRAME * 0.5f)));
    }

    EXPECT_GT(furthest, 0.03f);
}

/// How much the thighs take clothes along at most while a clip plays.
class CrouchTest : public testing::Test {
protected:
    void SetUp() override {
        ASSERT_NE(m_soft, nullptr);
        ASSERT_NE(m_moves, nullptr);
        ASSERT_TRUE(m_library->add(*m_moves));
        ASSERT_NE(m_animator, nullptr);
        m_animator->setBody(m_body, {}, {});
        m_soft->shape(m_body, 0.5f);
        m_soft->dress(m_body, std::vector<bool>(m_body.m_surface.m_positions.size(), false), {});
        const SoftMotion::Joints& joints = m_soft->joints();
        std::vector<ClothLimb> thighs;
        for (std::size_t side = 0; side < SoftMotion::THIGHS; ++side) {
            thighs.push_back(
                {.m_from = m_body.m_joints[joints.m_hips[side]], .m_to = m_body.m_joints[joints.m_knees[side]]});
        }
        m_soft->wear(SHORT, {.m_thighs = thighs, .m_endsAtHips = true});
        m_soft->wear(LONG, {.m_thighs = thighs});
    }

    /// The most that either thigh, the left one first, takes `garment` along in `seconds` of `clip`.
    std::array<float, SoftMotion::THIGHS> mostTaken(std::size_t garment, std::string_view clip, float seconds) {
        m_animator->play(m_library->findClip(clip).value(), true);
        std::array<float, SoftMotion::THIGHS> most{};
        for (float passed = 0.0f; passed < seconds; passed += FRAME) {
            m_animator->advance(FRAME);
            m_soft->advance(*m_animator, FRAME, {});
            const std::array<float, SoftMotion::THIGHS> taken = m_soft->takesAlong(garment);
            for (std::size_t side = 0; side < taken.size(); ++side) {
                most[side] = std::max(most[side], taken[side]);
            }
        }
        return most;
    }

    static constexpr std::size_t SHORT = 0;
    static constexpr std::size_t LONG = 1;

    const BodySpace& m_space = Testing::bodySpace();
    const BodyShape m_body = m_space.shape({});
    const std::unique_ptr<ArrayFile> m_moves = ArrayFile::create(Testing::readData("items/moves.mdca"));
    const std::unique_ptr<MotionLibrary> m_library = MotionLibrary::create(Testing::motionFile(), m_space);
    const std::unique_ptr<Animator> m_animator = Animator::create(m_space, *m_library);
    const std::unique_ptr<SoftMotion> m_soft = SoftMotion::create(Testing::bodyFile(), m_space);
};

TEST_F(CrouchTest, LetsClothesHangWhileTheCharacterWalks) {
    EXPECT_THAT(mostTaken(SHORT, "walk", 2.0f), testing::Each(0.0f));
}

TEST_F(CrouchTest, TakesShortClothesAlongOnTheSideOfARaisedThigh) {
    std::array<float, SoftMotion::THIGHS> most = mostTaken(SHORT, "kick", 2.5f);
    std::ranges::sort(most);

    EXPECT_FLOAT_EQ(most.front(), 0.0f);
    EXPECT_GT(most.back(), 0.3f);
}

TEST_F(CrouchTest, LeavesLongClothesHangingFromOneRaisedThigh) {
    EXPECT_THAT(mostTaken(LONG, "kick", 2.5f), testing::Each(0.0f));
}

TEST_F(CrouchTest, TakesLongClothesAlongWhenBothThighsAreRaised) {
    EXPECT_THAT(mostTaken(LONG, "crateLift", 2.0f), testing::Each(testing::Gt(0.8f)));
}

TEST_F(CrouchTest, PushesClothesLessTheMoreTheyAreTakenAlong) {
    static_cast<void>(mostTaken(SHORT, "crateLift", 1.0f));
    const std::array<float, SoftMotion::THIGHS> taken = m_soft->takesAlong(SHORT);
    ASSERT_THAT(taken, testing::Each(testing::Gt(0.0f)));

    const std::vector<ClothLimb> thighs = m_soft->thighs(SHORT);

    ASSERT_EQ(thighs.size(), taken.size());
    for (std::size_t side = 0; side < thighs.size(); ++side) {
        EXPECT_FLOAT_EQ(thighs[side].m_pushes, 1.0f - taken[side]);
    }
}

}  // namespace
}  // namespace MakersDozen::Creator
