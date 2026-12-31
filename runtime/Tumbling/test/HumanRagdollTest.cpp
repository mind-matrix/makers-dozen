#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Tumbling/HumanRagdoll.h"
#include "TumblingFixture.h"

namespace MakersDozen::Tumbling {
namespace {

using Junk::Core::Quat;
using Junk::Core::Vec3;

HumanRagdoll ragdollOf(const TestFaller& body) {
    HumanRagdoll ragdoll = HumanRagdoll::create(TestFaller::space()).value();
    ragdoll.setBody(body.body());
    return ragdoll;
}

float massOf(const HumanRagdoll& ragdoll) {
    float mass = 0.0f;
    for (const Character::RagdollPart& part : ragdoll.description().m_parts) {
        mass += part.m_body.m_mass;
    }
    return mass;
}

TEST(HumanRagdollTest, HasAPartForEachNode) {
    const HumanRagdoll ragdoll = ragdollOf(TestFaller({}));
    EXPECT_EQ(ragdoll.description().m_parts.size(), PART_COUNT);
    EXPECT_EQ(ragdoll.restPose().size(), PART_COUNT);
    EXPECT_FALSE(ragdoll.description().m_parts.front().m_joint.has_value());
}

TEST(HumanRagdollTest, WeighsWhatPeopleWeigh) {
    const float slim = massOf(ragdollOf(TestFaller({.m_heightCentimetres = 160.0f, .m_weight = 0.2f})));
    const float heavy = massOf(ragdollOf(TestFaller({.m_heightCentimetres = 180.0f, .m_weight = 0.9f})));
    EXPECT_GT(slim, 35.0f);
    EXPECT_LT(slim, 75.0f);
    EXPECT_GT(heavy, slim * 1.3f);
    EXPECT_LT(heavy, 190.0f);
}

TEST(HumanRagdollTest, ReachesAsHighAsTheHead) {
    const TestFaller body({});
    const HumanRagdoll ragdoll = ragdollOf(body);
    const auto& head = ragdoll.description().m_parts[static_cast<std::size_t>(BodyPart::HEAD)].m_body;
    const float neck = body.restOf("neck02").y;
    EXPECT_NEAR(neck + head.m_center.y + head.m_halfHeight + head.m_radius, body.body().m_height, 0.03f);
}

TEST(HumanRagdollTest, TurnsTheJointsBackToHowTheyWere) {
    const TestFaller body({});
    const HumanRagdoll ragdoll = ragdollOf(body);
    body.animator().play(Roaming::motionLibrary().findClip("run").value(), true);
    body.animator().advance(0.4f);

    const auto globals = body.joints();
    const PartPlaces parts = ragdoll.partsOf(globals, {});
    std::vector<Quat> locals;
    std::ranges::transform(
        body.animator().locals(), std::back_inserter(locals), [](const auto& local) { return local.rotation; });
    ragdoll.turnJoints(parts, locals);

    std::vector<Quat> turned(locals.size());
    const auto parents = TestFaller::space().jointParents();
    for (std::size_t joint = 0; joint < locals.size(); ++joint) {
        turned[joint] =
            parents[joint] < 0 ? locals[joint] : turned[static_cast<std::size_t>(parents[joint])] * locals[joint];
    }
    for (const char* joint : {"neck01", "wrist.L", "wrist.R", "lowerleg01.L", "foot.R"}) {
        const std::size_t at = TestFaller::jointOf(joint);
        EXPECT_GT(std::abs(dot(normalize(turned[at]), globals[at].rotation)), 0.99f) << joint;
    }
}

TEST(HumanRagdollTest, HoldsTheArmsOutToBrace) {
    const TestFaller body({});
    const HumanRagdoll ragdoll = ragdollOf(body);
    body.animator().advance(0.1f);
    const PartPlaces parts = ragdoll.partsOf(body.joints(), {});
    const Vec3 arm = normalize(body.restOf("lowerarm01.L") - body.restOf("upperarm01.L"));
    const auto aheadOf = [&](float share) {
        const auto braced = ragdoll.braced(parts, 1.0f, share);
        return rotate(braced[static_cast<std::size_t>(BodyPart::LEFT_UPPER_ARM)].rotation, arm).z;
    };
    EXPECT_GT(aheadOf(1.0f), aheadOf(0.0f) + 0.4f);
}

}  // namespace
}  // namespace MakersDozen::Tumbling
