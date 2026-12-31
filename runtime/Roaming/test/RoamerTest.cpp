#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Roaming/Roamer.h"
#include "RoamingFixture.h"
#include "RoamingWorld.h"

namespace MakersDozen::Roaming {
namespace {

using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr RoamerBody BODY{};

/// Someone who starts at the origin and looks along +Z.
class RoamerTest : public testing::Test {
protected:
    void SetUp() override {
        ASSERT_NE(roamingMotion(), nullptr);
        m_roamer = Roamer::create(roamingMotion(), m_world.physics(), BODY, {});
        ASSERT_NE(m_roamer, nullptr);
    }

    /// Goes on as `wish` says for `seconds`.
    void go(float seconds, const RoamWish& wish) {
        for (float gone = 0.0f; gone < seconds; gone += FRAME) {
            const Vec3 before = m_roamer->standing().m_place;
            m_roamer->advance(FRAME, wish);
            const Vec3 moved = m_roamer->standing().m_place - before;
            m_fastest = std::max(m_fastest, length(moved) / FRAME);
            m_highest = std::max(m_highest, m_roamer->standing().m_place.y);
            m_hasActed = m_hasActed || m_roamer->doing() == Doing::ACTING;
            std::ignore = m_world.physics().step(FRAME);
        }
    }

    [[nodiscard]] static Vec3 place(const Roamer& roamer) {
        return roamer.standing().m_place;
    }

    [[nodiscard]] Vec3 place() const {
        return place(*m_roamer);
    }

    /// Where the soles are under the ankles, of someone who looks along +Z. The sideways place is that from the hip.
    [[nodiscard]] std::array<Vec3, 2> soles() const {
        std::vector<Junk::Core::Transform> pose(motionLibrary().rig().m_nodes.m_parents.size());
        m_roamer->sample(pose);
        std::array<Vec3, 2> soles{};
        for (std::size_t side = 0; side < soles.size(); ++side) {
            soles[side] = place() + pose[roamingMotion()->ankles()[side]].translation * BODY.m_legLength;
        }
        return soles;
    }

    RoamingWorld m_world;
    std::unique_ptr<Roamer> m_roamer;
    float m_fastest = 0.0f;
    float m_highest = 0.0f;
    bool m_hasActed = false;
};

TEST_F(RoamerTest, StandsWhereItIsPut) {
    go(3.0f, {});
    EXPECT_LT(length(place()), 0.15f);
    EXPECT_NEAR(m_roamer->standing().m_heading, 0.0f, 0.1f);
}

TEST_F(RoamerTest, WalksWhereThePlayerWants) {
    go(4.0f, {.m_way = AHEAD});
    EXPECT_GT(place().z, 3.5f);
    EXPECT_LT(std::abs(place().x), 0.4f);
    EXPECT_NEAR(m_roamer->velocity().z, 1.4f, 0.4f);
}

TEST_F(RoamerTest, RunsFasterThanItWalks) {
    go(4.0f, {.m_way = AHEAD, .m_runs = true});
    EXPECT_GT(m_roamer->velocity().z, 2.2f);
}

TEST_F(RoamerTest, TurnsAround) {
    go(2.0f, {.m_way = AHEAD});
    go(2.5f, {.m_way = AHEAD * -1.0f});
    EXPECT_LT(m_roamer->velocity().z, -0.8f);
    EXPECT_GT(std::abs(m_roamer->standing().m_heading), 2.6f);
}

TEST_F(RoamerTest, GetsFasterAndSlowerNoHarderThanPeopleDo) {
    constexpr float HARDEST = 9.0f;
    Vec3 before = m_roamer->velocity();
    for (const RoamWish& wish : {RoamWish{.m_way = AHEAD, .m_runs = true}, RoamWish{}, RoamWish{.m_way = AHEAD}}) {
        for (int frame = 0; frame < 120; ++frame) {
            go(FRAME, wish);
            EXPECT_LT(length(m_roamer->velocity() - before) / FRAME, HARDEST);
            before = m_roamer->velocity();
        }
    }
}

TEST_F(RoamerTest, KeepsToARecordingWhileItGoesSteadilyOn) {
    for (const bool runs : {false, true}) {
        const RoamWish goes{.m_way = AHEAD, .m_runs = runs};
        m_roamer->moveTo({});
        go(3.0f, goes);
        const std::uint32_t before = m_roamer->matcher().changes();
        go(10.0f, goes);
        EXPECT_LE(m_roamer->matcher().changes() - before, 3U) << (runs ? "running" : "walking");
    }
}

TEST_F(RoamerTest, KeepsItsFeetWhereItHasStopped) {
    go(2.0f, {.m_way = AHEAD});
    go(2.0f, {});
    const std::array<Vec3, 2> stopped = soles();
    for (int frame = 0; frame < 300; ++frame) {
        go(FRAME, {});
        for (std::size_t side = 0; side < stopped.size(); ++side) {
            EXPECT_LT(length(soles()[side] - stopped[side]), 0.02f);
        }
    }
}

TEST_F(RoamerTest, KeepsItsFeetOutOfAWallItWalksAgainst) {
    constexpr float FRONT = 2.0f;
    constexpr float FOOT = 0.2f;
    m_world.addBox({0.0f, 1.5f, FRONT + 0.5f}, {4.0f, 1.5f, 0.5f});
    go(2.0f, {.m_way = AHEAD});
    for (int frame = 0; frame < 180; ++frame) {
        go(FRAME, {.m_way = AHEAD});
        for (const Vec3& sole : soles()) {
            EXPECT_LT(sole.z + FOOT, FRONT + 0.05f);
        }
    }
}

TEST_F(RoamerTest, GoesSidewaysWhileItFacesAhead) {
    go(4.0f, {.m_way = {1.0f, 0.0f, 0.0f}, .m_facing = 0.0f});
    EXPECT_GT(place().x, 2.0f);
    EXPECT_NEAR(m_roamer->standing().m_heading, 0.0f, 0.35f);
}

TEST_F(RoamerTest, StopsAtAWall) {
    m_world.addBox({0.0f, 2.0f, 3.0f}, {3.0f, 2.0f, 0.2f});
    go(4.0f, {.m_way = AHEAD, .m_runs = true});
    EXPECT_LT(place().z, 2.8f);
    EXPECT_GT(place().z, 1.8f);
    EXPECT_LT(length(m_roamer->velocity()), 0.3f);
}

TEST_F(RoamerTest, StepsUpAndDown) {
    m_world.addBox({0.0f, 0.1f, 4.0f}, {2.0f, 0.1f, 1.0f});
    go(3.0f, {.m_way = AHEAD});
    EXPECT_NEAR(place().y, 0.2f, 0.03f);
    go(2.5f, {.m_way = AHEAD});
    EXPECT_NEAR(place().y, 0.0f, 0.03f) << place().z;
    EXPECT_FALSE(m_hasActed);
}

TEST_F(RoamerTest, FollowsThePlayerAtOnce) {
    go(1.0f, {});
    go(0.35f, {.m_way = AHEAD});
    EXPECT_GT(m_roamer->velocity().z, 0.9f);
    go(0.5f, {});
    EXPECT_LT(length(m_roamer->velocity()), 0.25f);
    go(0.5f, {.m_way = {1.0f, 0.0f, 0.0f}});
    EXPECT_GT(m_roamer->velocity().x, 1.0f);
    EXPECT_LT(std::abs(m_roamer->velocity().z), 0.2f);
}

TEST_F(RoamerTest, WalksUpAndDownStairsStraightAhead) {
    constexpr float RISE = 0.17f;
    constexpr float TREAD = 0.3f;
    constexpr int STEPS = 8;
    for (int step = 0; step < STEPS; ++step) {
        const float top = RISE * static_cast<float>(step + 1);
        const float first = 3.0f + TREAD * static_cast<float>(step);
        const float last = 8.0f + TREAD * static_cast<float>(STEPS - step);
        m_world.addBox({0.0f, 0.5f * top, 0.5f * (first + last)}, {1.5f, 0.5f * top, 0.5f * (last - first)});
    }
    for (const bool runs : {false, true}) {
        const RoamWish goes{.m_way = AHEAD, .m_runs = runs};
        m_roamer->moveTo({});
        float aside = 0.0f;
        float slowest = 10.0f;
        m_highest = 0.0f;
        go(1.0f, goes);
        for (int frame = 0; frame < 900 && place().z < 13.0f; ++frame) {
            go(FRAME, goes);
            aside = std::max(aside, std::abs(place().x));
            slowest = std::min(slowest, m_roamer->velocity().z);
        }
        EXPECT_GE(place().z, 13.0f) << (runs ? "running" : "walking");
        EXPECT_NEAR(m_highest, RISE * static_cast<float>(STEPS), 0.03f);
        EXPECT_LT(aside, 0.02f);
        EXPECT_GT(slowest, runs ? 1.9f : 0.85f);
        EXPECT_FALSE(m_hasActed);
    }
}

TEST_F(RoamerTest, GoesOnAlongAWall) {
    m_world.addBox({0.0f, 2.0f, 2.0f}, {20.0f, 2.0f, 0.2f});
    go(5.0f, {.m_way = normalize(Vec3{1.0f, 0.0f, 1.0f})});
    EXPECT_GT(place().x, 3.0f);
    EXPECT_LT(place().z, 1.8f);
    EXPECT_GT(m_roamer->velocity().x, 0.7f);
}

TEST_F(RoamerTest, KeepsItsSpeedWhenItJumps) {
    for (const bool runs : {false, true}) {
        const RoamWish goes{.m_way = AHEAD, .m_runs = runs};
        m_roamer->moveTo({});
        go(2.0f, goes);
        m_hasActed = false;
        const float from = place().z;
        go(FRAME, {.m_way = AHEAD, .m_runs = runs, .m_jumps = true});
        go(2.0f - FRAME, goes);
        EXPECT_TRUE(m_hasActed);
        EXPECT_GT(place().z - from, runs ? 5.4f : 2.4f) << (runs ? "running" : "walking");
        EXPECT_LT(std::abs(place().x), 0.05f);
    }
}

TEST_F(RoamerTest, SavesAJumpForTheObstacleItIsMeantFor) {
    m_world.addBox({0.0f, 0.3f, 5.0f}, {3.0f, 0.3f, 0.15f});
    for (const bool runs : {false, true}) {
        const RoamWish goes{.m_way = AHEAD, .m_runs = runs};
        for (float early = 0.0f; early < 0.7f; early += 0.1f) {
            m_roamer->moveTo({.m_place = {0.0f, 0.0f, 0.0f}});
            const float asks = 4.4f - early * (runs ? 3.0f : 1.4f);
            for (int frame = 0; frame < 400 && place().z < asks; ++frame) {
                go(FRAME, goes);
            }
            go(FRAME, {.m_way = AHEAD, .m_runs = runs, .m_jumps = true});
            go(3.0f, goes);
            EXPECT_GT(place().z, 5.8f) << (runs ? "running" : "walking") << " asked " << early << " s early";
        }
    }
}

TEST_F(RoamerTest, LeapsOverAWall) {
    m_world.addBox({0.0f, 0.4f, 5.0f}, {3.0f, 0.4f, 0.15f});
    go(1.0f, {.m_way = AHEAD, .m_runs = true});
    while (place().z < 2.8f) {
        go(FRAME, {.m_way = AHEAD, .m_runs = true});
    }
    go(1.6f, {.m_way = AHEAD, .m_runs = true, .m_jumps = true});
    EXPECT_TRUE(m_hasActed);
    EXPECT_GT(place().z, 5.8f);
    EXPECT_NEAR(place().y, 0.0f, 0.05f);
    EXPECT_LT(m_fastest, 6.0f);
}

TEST_F(RoamerTest, StepsOverWhatIsLowWithOneFootOnTheGround) {
    constexpr float TOP = 0.52f;
    constexpr float FRONT = 3.0f;
    constexpr float DEPTH = 0.06f;
    m_world.addBox({0.0f, 0.5f * TOP, FRONT + 0.5f * DEPTH}, {1.5f, 0.5f * TOP, 0.5f * DEPTH});
    for (const float from : {1.4f, 1.8f, 2.2f, 2.6f}) {
        m_roamer->moveTo({});
        while (place().z < from) {
            go(FRAME, {.m_way = AHEAD});
        }
        std::array<float, 2> lowest{10.0f, 10.0f};
        bool hasSteppedOver = false;
        for (int frame = 0; frame < 240; ++frame) {
            go(FRAME, {.m_way = AHEAD, .m_jumps = true});
            const bool stepsOver =
                m_roamer->doing() == Doing::ACTING && m_roamer->action()->m_kind == ActionKind::STEP_OVER;
            hasSteppedOver = hasSteppedOver || stepsOver;
            const std::array<Vec3, 2> feet = soles();
            for (std::size_t side = 0; side < feet.size(); ++side) {
                if (feet[side].z > FRONT && feet[side].z < FRONT + DEPTH) {
                    lowest[side] = std::min(lowest[side], feet[side].y);
                }
            }
            if (stepsOver) {
                EXPECT_LT(std::min(feet[0].y, feet[1].y), 0.12f);
            }
        }
        EXPECT_TRUE(hasSteppedOver) << "from " << from;
        EXPECT_GT(std::min(lowest[0], lowest[1]), TOP - 0.02f) << "from " << from;
        EXPECT_GT(place().z, FRONT + 1.0f);
    }
}

TEST_F(RoamerTest, StepsUpWithTheOtherFootOnTheGroundUntilItIsUp) {
    constexpr float TOP = 0.6f;
    constexpr float FRONT = 3.0f;
    m_world.addBox({0.0f, 0.5f * TOP, FRONT + 2.0f}, {2.0f, 0.5f * TOP, 2.0f});
    go(1.0f, {.m_way = AHEAD});
    float highestWithAFootDown = 0.0f;
    for (int frame = 0; frame < 240; ++frame) {
        go(FRAME, {.m_way = AHEAD, .m_jumps = true});
        const std::array<Vec3, 2> feet = soles();
        if (std::min(feet[0].y, feet[1].y) < 0.03f) {
            highestWithAFootDown = std::max({highestWithAFootDown, feet[0].y, feet[1].y});
        }
        for (const Vec3& foot : feet) {
            if (foot.z > FRONT) {
                EXPECT_GT(foot.y, TOP - 0.05f);
            }
        }
    }
    EXPECT_GT(highestWithAFootDown, TOP - 0.02f);
    EXPECT_NEAR(place().y, TOP, 0.03f);
}

TEST_F(RoamerTest, FoldsNoLegFurtherThanPeopleCan) {
    constexpr float LEAST = 0.09f;
    constexpr float FRONT = 5.0f;
    m_world.addBox({0.0f, 0.475f, FRONT + 0.15f}, {3.0f, 0.475f, 0.15f});
    std::vector<Junk::Core::Transform> pose(motionLibrary().rig().m_nodes.m_parents.size());
    for (const bool runs : {false, true}) {
        for (const float from : {2.8f, 3.1f, 3.4f, 3.7f, 4.0f, 4.3f, 4.6f}) {
            m_roamer->moveTo({});
            while (place().z < from) {
                go(FRAME, {.m_way = AHEAD, .m_runs = runs});
            }
            for (int frame = 0; frame < 120; ++frame) {
                go(FRAME, {.m_way = AHEAD, .m_runs = runs, .m_jumps = true});
                m_roamer->sample(pose);
                for (const std::uint32_t ankle : roamingMotion()->ankles()) {
                    EXPECT_GT(1.0f + pose[0].translation.y - pose[ankle].translation.y, LEAST) << "from " << from;
                }
            }
        }
    }
}

TEST_F(RoamerTest, RunsOnAfterALeap) {
    m_world.addBox({0.0f, 0.3f, 6.0f}, {2.0f, 0.3f, 0.1f});
    go(1.0f, {.m_way = AHEAD, .m_runs = true});
    float slowest = 10.0f;
    while (place().z < 10.0f) {
        go(FRAME, {.m_way = AHEAD, .m_runs = true, .m_jumps = place().z > 4.0f});
        slowest = std::min(slowest, m_roamer->velocity().z);
    }
    EXPECT_TRUE(m_hasActed);
    EXPECT_GT(slowest, 2.0f);
}

TEST_F(RoamerTest, VaultsOverAWallWithAHandOnIt) {
    constexpr float TOP = 1.1f;
    m_world.addBox({0.0f, 0.5f * TOP, 6.0f}, {3.0f, 0.5f * TOP, 0.15f});
    while (place().z < 4.0f) {
        go(FRAME, {.m_way = AHEAD, .m_runs = true});
    }
    float held = 0.0f;
    for (int frame = 0; frame < 110; ++frame) {
        go(FRAME, {.m_way = AHEAD, .m_runs = true, .m_jumps = true});
        for (const Creator::SteeredHand& hand : m_roamer->hands()) {
            if (hand.m_share > 0.99f) {
                held += FRAME;
                EXPECT_NEAR(hand.m_wrist.translation.y, TOP, 0.2f);
                EXPECT_NEAR(hand.m_wrist.translation.z, 6.0f, 0.25f);
            }
        }
    }
    EXPECT_GT(held, 0.1f);
    EXPECT_GT(place().z, 6.8f);
    EXPECT_NEAR(place().y, 0.0f, 0.05f);
}

TEST_F(RoamerTest, WalksUpToALedgeAndClimbsIt) {
    constexpr float TOP = 1.7f;
    m_world.addBox({0.0f, 0.5f * TOP, 3.5f}, {2.0f, 0.5f * TOP, 1.6f});
    while (place().z < 0.9f) {
        go(FRAME, {.m_way = AHEAD});
    }
    go(FRAME, {.m_jumps = true});
    go(4.5f, {});
    EXPECT_TRUE(m_hasActed);
    EXPECT_NEAR(place().y, TOP, 0.03f);
    EXPECT_GT(place().z, 2.0f);
    EXPECT_LT(m_fastest, 4.0f);
}

TEST_F(RoamerTest, HoldsTheEdgeWithBothHandsWhileItClimbs) {
    constexpr float TOP = 1.5f;
    m_world.addBox({0.0f, 0.5f * TOP, 2.0f}, {2.0f, 0.5f * TOP, 1.5f});
    go(FRAME, {.m_jumps = true});
    float held = 0.0f;
    for (int frame = 0; frame < 240; ++frame) {
        go(FRAME, {});
        const std::array<Creator::SteeredHand, 2> hands = m_roamer->hands();
        if (hands[0].m_share > 0.99f && hands[1].m_share > 0.99f) {
            held += FRAME;
            EXPECT_GT(hands[0].m_wrist.translation.x, hands[1].m_wrist.translation.x + 0.2f);
            EXPECT_NEAR(hands[0].m_wrist.translation.y, TOP, 0.2f);
        }
    }
    EXPECT_GT(held, 0.8f);
}

TEST_F(RoamerTest, LeavesAWallAloneThatIsTooHighToClimb) {
    m_world.addBox({0.0f, 1.5f, 2.0f}, {2.0f, 1.5f, 1.5f});
    go(FRAME, {.m_jumps = true});
    go(2.0f, {});
    EXPECT_LT(place().z, 0.5f);
    EXPECT_NEAR(place().y, 0.0f, 0.05f);
}

TEST_F(RoamerTest, ClimbsOnlyWhatIsOnTheLayersItMay) {
    constexpr std::uint8_t LAYER = 3;
    m_world.addBox({0.0f, 0.4f, 7.0f}, {2.0f, 0.4f, 3.0f}, 0.0f, LAYER);
    RoamerBody body = BODY;
    body.m_climbs &= ~(1U << LAYER);
    m_roamer = Roamer::create(roamingMotion(), m_world.physics(), body, {});
    ASSERT_NE(m_roamer, nullptr);
    go(3.0f, {.m_way = AHEAD});
    go(FRAME, {.m_way = AHEAD, .m_jumps = true});
    go(3.0f, {.m_way = AHEAD});
    EXPECT_LT(place().z, 4.0f);
    EXPECT_NEAR(place().y, 0.0f, 0.05f);
}

TEST_F(RoamerTest, GetsOntoBlocksOfEveryHeightWithinReach) {
    for (float top = 0.4f; top < 2.0f * BODY.m_legLength; top += 0.1f) {
        for (const bool runs : {false, true}) {
            RoamingWorld world;
            world.addBox({0.0f, 0.5f * top, 7.0f}, {2.0f, 0.5f * top, 3.0f});
            const std::unique_ptr<Roamer> roamer = Roamer::create(roamingMotion(), world.physics(), BODY, {});
            const RoamWish goes{.m_way = AHEAD, .m_runs = runs};
            for (int frame = 0; frame < 400 && roamer->standing().m_place.z < (runs ? 2.0f : 3.6f); ++frame) {
                roamer->advance(FRAME, goes);
            }
            float highest = 0.0f;
            for (int frame = 0; frame < 210; ++frame) {
                roamer->advance(FRAME, {.m_way = AHEAD, .m_runs = runs, .m_jumps = frame == 0});
                highest = roamer->doing() == Doing::GOING ? std::max(highest, place(*roamer).y) : highest;
            }
            EXPECT_NEAR(highest, top, 0.06f) << (runs ? "running" : "walking");
        }
    }
}

TEST_F(RoamerTest, DoesNotJumpThroughAWall) {
    m_world.addBox({0.0f, 1.5f, 6.0f}, {3.0f, 1.5f, 0.1f});
    for (const bool runs : {false, true}) {
        for (float from = 2.0f; from < 5.6f; from += 0.4f) {
            m_roamer->moveTo({.m_place = {0.0f, 0.0f, from}});
            go(0.4f, {.m_way = AHEAD, .m_runs = runs});
            go(FRAME, {.m_way = AHEAD, .m_runs = runs, .m_jumps = true});
            go(2.0f, {.m_way = AHEAD, .m_runs = runs});
            EXPECT_LT(place().z, 5.75f) << (runs ? "running" : "walking") << " from " << from;
        }
    }
}

TEST_F(RoamerTest, SteppingOffALowBlockTakesAsLongAsItWouldFall) {
    m_world.addBox({0.0f, 0.2f, 0.0f}, {2.0f, 0.2f, 1.2f});
    m_roamer = Roamer::create(roamingMotion(), m_world.physics(), BODY, {.m_place = {0.0f, 0.4f, 0.0f}});
    float steepest = 0.0f;
    for (int frame = 0; frame < 150; ++frame) {
        const float before = place().y;
        go(FRAME, {.m_way = AHEAD});
        steepest = std::max(steepest, (before - place().y) / FRAME);
    }
    EXPECT_NEAR(place().y, 0.0f, 0.03f);
    EXPECT_LT(steepest, 3.2f);
}

TEST_F(RoamerTest, JumpsOntoABox) {
    m_world.addBox({0.0f, 0.3f, 3.0f}, {2.0f, 0.3f, 2.0f});
    go(0.5f, {});
    go(0.6f, {.m_way = AHEAD});
    go(1.6f, {.m_way = AHEAD, .m_jumps = true});
    EXPECT_TRUE(m_hasActed);
    EXPECT_NEAR(place().y, 0.6f, 0.05f);
}

TEST_F(RoamerTest, HopsWhereItStands) {
    go(0.5f, {});
    go(3.0f, {.m_jumps = true});
    EXPECT_TRUE(m_hasActed);
    EXPECT_EQ(m_roamer->doing(), Doing::GOING);
    EXPECT_LT(length(place()), 0.6f);
}

TEST_F(RoamerTest, LeavesTheGroundSoonAfterItIsAsked) {
    go(0.5f, {});
    float takes = 0.0f;
    go(FRAME, {.m_jumps = true});
    while (m_roamer->footing() > 0.5f && takes < 2.0f) {
        go(FRAME, {});
        takes += FRAME;
    }
    EXPECT_LT(takes, 0.5f);
}

TEST_F(RoamerTest, JumpsOnceEachTimeItIsAsked) {
    go(4.0f, {.m_jumps = true});
    EXPECT_EQ(m_roamer->doing(), Doing::GOING);
    m_hasActed = false;
    go(1.0f, {.m_jumps = true});
    EXPECT_FALSE(m_hasActed);
}

TEST_F(RoamerTest, FallsOffAnEdgeAndGoesOn) {
    m_world.addBox({0.0f, 0.75f, 0.0f}, {2.0f, 0.75f, 2.0f});
    m_roamer->moveTo({.m_place = {0.0f, 1.5f, 0.0f}});
    bool hasFallen = false;
    for (int frame = 0; frame < 240; ++frame) {
        go(FRAME, {.m_way = AHEAD});
        hasFallen = hasFallen || m_roamer->doing() == Doing::FALLING;
    }
    EXPECT_TRUE(hasFallen);
    EXPECT_EQ(m_roamer->doing(), Doing::GOING);
    EXPECT_NEAR(place().y, 0.0f, 0.05f);
    EXPECT_GT(m_roamer->velocity().z, 0.7f);
}

TEST_F(RoamerTest, FallsWhereThereIsNoFloor) {
    m_roamer->moveTo({.m_place = {0.0f, 0.0f, 59.0f}});

    go(3.0f, {.m_way = AHEAD});

    EXPECT_EQ(m_roamer->doing(), Doing::FALLING);
    EXPECT_LT(place().y, -3.0f);
}

/// The pose at the first moment of a recording of `kind`.
std::vector<Junk::Core::Transform> lyingAs(ActionKind kind) {
    const auto& actions = roamingMotion()->actions();
    const auto action = std::ranges::find(actions, kind, &Action::m_kind);
    const Junk::Animation::MotionDatabase& database = *roamingMotion()->database();
    std::vector<Junk::Core::Transform> pose(database.nodeCount());
    database.sample({.m_frame = action->m_first}, 0.0f, pose);
    return pose;
}

TEST_F(RoamerTest, GetsUpFromTheSideItLiesOn) {
    for (const ActionKind kind : {ActionKind::RISE_FROM_FRONT, ActionKind::RISE_FROM_BACK}) {
        const std::vector<Junk::Core::Transform> pose = lyingAs(kind);
        std::vector<Junk::Core::Quat> joints;
        std::ranges::transform(pose, std::back_inserter(joints), &Junk::Core::Transform::rotation);
        const Junk::Core::Transform hips{.translation = {2.0f, 0.15f, 3.0f}, .rotation = joints.front()};
        ASSERT_TRUE(m_roamer->rise({.m_hips = hips, .m_joints = joints}));
        ASSERT_NE(m_roamer->action(), nullptr);
        EXPECT_EQ(m_roamer->action()->m_kind, kind);
        EXPECT_FLOAT_EQ(m_roamer->footing(), 0.0f);
        go(7.0f, {});
        EXPECT_EQ(m_roamer->doing(), Doing::GOING);
        EXPECT_FLOAT_EQ(m_roamer->footing(), 1.0f);
        EXPECT_LT(std::hypot(place().x - 2.0f, place().z - 3.0f), 1.5f);
        EXPECT_NEAR(place().y, 0.0f, 0.02f);
    }
}

TEST_F(RoamerTest, WalksThroughBodiesOnLayersItDoesNotMeet) {
    constexpr std::uint8_t BODIES = 5;
    constexpr std::uint8_t WALKERS = 6;
    m_world.physics().setLayersCollide(BODIES, WALKERS, false);
    m_world.addBox({0.0f, 0.5f, 2.0f}, {1.0f, 0.5f, 0.3f}, 0.0f, BODIES);
    m_roamer.reset();
    m_roamer = Roamer::create(roamingMotion(), m_world.physics(), {.m_layer = WALKERS}, {});
    ASSERT_NE(m_roamer, nullptr);
    go(4.0f, {.m_way = AHEAD});
    EXPECT_GT(place().z, 3.0f);
    EXPECT_LT(m_highest, 0.05f);
}

}  // namespace
}  // namespace MakersDozen::Roaming
