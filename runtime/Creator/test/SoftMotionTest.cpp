#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <numbers>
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

}  // namespace
}  // namespace MakersDozen::Creator
