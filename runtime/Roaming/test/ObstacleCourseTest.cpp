#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "CreatorTestData.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Creator/Soles.h"
#include "MakersDozen/Roaming/Roamer.h"
#include "RoamingFixture.h"
#include "RoamingWorld.h"

namespace MakersDozen::Roaming {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
/// How high something may be at the most, as a share of the length of the legs, that everybody gets over or onto.
constexpr float HIGHEST_VAULT = 1.5f;
constexpr float HIGHEST_CLIMB = 2.5f;
/// How deep something is at least that the character gets onto rather than over.
constexpr float ONTO_FROM = 1.0f;
/// How hard a joint may jolt, in metres a second squared.
constexpr float HARDEST_JOLT = 1100.0f;
/// How deep the ball of a foot, a knee or the head may be in an obstacle, and one leg in the other one.
constexpr float DEEPEST = 0.14f;
constexpr float DEEPEST_LEG = 0.05f;
/// How near a thigh may come to the trunk, as the cosine of the angle between them.
constexpr float MOST_FOLDED = 0.88f;
/// How near an ankle may come to its hip, as a share of the length of the legs.
constexpr float NEAREST_ANKLE = 0.3f;
/// How thick two shins are together, and a thigh with a shin.
constexpr float SHINS = 0.085f;
constexpr float THIGH_AND_SHIN = 0.10f;
/// From which share on of the way to its place on the obstacle a hand holds on.
constexpr float HOLDS_AT = 0.98f;
/// For how long a hand is watched from then on, in seconds.
constexpr float TAKES_HOLD = 0.15f;
constexpr float AFTERWARDS = 0.4f;
constexpr float LONGEST = 8.0f;

struct Person {
    std::string_view m_name;
    float m_centimetres;
    float m_weight;
    float m_muscle;
    /// How far a hand may be from where it takes hold of an obstacle, in metres.
    float m_reaches;
};

struct Obstacle {
    float m_height;
    float m_depth;
};

/// How a character comes to an obstacle: after standing in front of it, walking, running, or walking at an angle.
struct Approach {
    std::string_view m_name;
    float m_from;
    float m_jumpsAt;
    bool m_runs = false;
    float m_heading = 0.0f;
    float m_waits = 0.0f;
};

constexpr std::array<Approach, 4> APPROACHES{
    {{.m_name = "touching", .m_from = 0.6f, .m_jumpsAt = 0.6f, .m_waits = 1.6f},
     {.m_name = "walking", .m_from = 3.0f, .m_jumpsAt = 1.1f},
     {.m_name = "running", .m_from = 6.0f, .m_jumpsAt = 2.4f, .m_runs = true},
     {.m_name = "askew", .m_from = 3.0f, .m_jumpsAt = 1.2f, .m_heading = 0.45f}}};

/// How near the line from `a` to `b` comes to that from `c` to `d`.
float between(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) {
    constexpr int PARTS = 6;
    float nearest = length(a - c);
    for (int first = 0; first <= PARTS; ++first) {
        for (int second = 0; second <= PARTS; ++second) {
            const Vec3 one = lerp(a, b, static_cast<float>(first) / PARTS);
            const Vec3 other = lerp(c, d, static_cast<float>(second) / PARTS);
            nearest = std::min(nearest, length(one - other));
        }
    }
    return nearest;
}

/// What is wrong with how somebody got over or onto something, at the worst.
struct Flaws {
    float m_jolt = 0.0f;
    float m_inside = 0.0f;
    float m_legs = 0.0f;
    float m_hands = 0.0f;
    float m_folded = -1.0f;
    float m_ankle = 1.0f;
};

class ObstacleCourseTest : public testing::TestWithParam<std::tuple<Person, Obstacle>> {
protected:
    void SetUp() override {
        ASSERT_NE(roamingMotion(), nullptr);
        const auto& [person, obstacle] = GetParam();
        m_obstacle = obstacle;
        Creator::CharacterRecipe recipe;
        recipe.m_heightCentimetres = person.m_centimetres;
        recipe.m_weight = person.m_weight;
        recipe.m_muscle = person.m_muscle;
        m_body = m_space.shape(recipe);
        m_world.addBox(
            {0.0f, 0.5f * obstacle.m_height, 0.5f * obstacle.m_depth},
            {3.0f, 0.5f * obstacle.m_height, 0.5f * obstacle.m_depth});
        m_animator = Creator::Animator::create(m_space, motionLibrary());
        ASSERT_NE(m_animator, nullptr);
        const std::array<Vec3, 2> ankles{m_body.m_joints[joint("foot.L")], m_body.m_joints[joint("foot.R")]};
        m_animator->setBody(m_body, Creator::solesOf(m_body.m_surface.m_positions, ankles), {});
    }

    [[nodiscard]] std::size_t joint(const std::string& name) const {
        return m_space.findJoint(name).value();
    }

    [[nodiscard]] Vec3 at(const std::string& name) const {
        return m_now[joint(name)];
    }

    [[nodiscard]] bool canGetPast() const {
        const float most = m_obstacle.m_depth < ONTO_FROM ? HIGHEST_VAULT : HIGHEST_CLIMB;
        return m_obstacle.m_height < most * m_animator->legLength();
    }

    /// Comes as `approach` says and jumps once.
    void come(const Approach& approach) {
        const Vec3 way{std::sin(approach.m_heading), 0.0f, std::cos(approach.m_heading)};
        m_roamer = Roamer::create(
            roamingMotion(),
            m_world.physics(),
            {.m_legLength = m_animator->legLength(), .m_height = m_body.m_height},
            {.m_place = way * -approach.m_from, .m_heading = approach.m_heading});
        ASSERT_NE(m_roamer, nullptr);
        m_animator->steer(*m_roamer, m_roamer->floor());
        m_flaws = {};
        m_held = {};
        m_before.clear();
        m_now.clear();
        float jumped = LONGEST;
        float ends = LONGEST;
        bool hasActed = false;
        for (float time = 0.0f; time < ends; time += FRAME) {
            const float away = -m_roamer->standing().m_place.z / way.z;
            if (jumped == LONGEST && time >= approach.m_waits && away < approach.m_jumpsAt) {
                jumped = time;
            }
            step({.m_way = way, .m_runs = approach.m_runs, .m_jumps = time >= jumped && time < jumped + 0.1f});
            const bool isActing = m_roamer->doing() == Doing::ACTING;
            if (hasActed && !isActing && ends == LONGEST) {
                ends = time + AFTERWARDS;
            }
            hasActed = hasActed || isActing;
            if (time >= jumped) {
                watch();
            }
        }
    }

    void step(const RoamWish& wish) {
        m_roamer->advance(FRAME, wish);
        std::ignore = m_world.physics().step(FRAME);
        const Creator::CharacterPlace place = m_roamer->place();
        m_animator->setPlace(place);
        m_animator->advance(FRAME);
        const Transform whole{.translation = place.m_position, .rotation = Quat::fromAxisAngle(UP, place.m_heading)};
        m_earlier = std::exchange(m_before, std::exchange(m_now, {}));
        for (const Transform& global : m_animator->globals()) {
            m_now.push_back(whole.translation + rotate(whole.rotation, global.translation));
        }
    }

    void watch() {
        for (std::size_t index = 0; index < m_earlier.size(); ++index) {
            const Vec3 jolt = m_now[index] - m_before[index] * 2.0f + m_earlier[index];
            m_flaws.m_jolt = std::max(m_flaws.m_jolt, length(jolt) / (FRAME * FRAME));
        }
        for (const std::string side : {".L", ".R"}) {
            for (const std::string name : {"toe1-1", "foot", "lowerleg01"}) {
                m_flaws.m_inside = std::max(m_flaws.m_inside, inside(at(name + side)));
            }
            const Vec3 hip = at("upperleg01" + side);
            const float ankle = length(at("foot" + side) - hip) / m_animator->legLength();
            m_flaws.m_ankle = std::min(m_flaws.m_ankle, ankle);
            const Vec3 thigh = normalize(at("lowerleg01" + side) - hip);
            m_flaws.m_folded = std::max(m_flaws.m_folded, dot(thigh, normalize(at("spine01") - at("spine05"))));
        }
        m_flaws.m_inside = std::max(m_flaws.m_inside, inside(at("head")));
        const std::array<Creator::SteeredHand, 2> hands = m_roamer->hands();
        for (std::size_t side = 0; side < hands.size(); ++side) {
            m_held[side] = hands[side].m_share > HOLDS_AT ? m_held[side] + FRAME : 0.0f;
            if (m_held[side] > 0.0f && m_held[side] < TAKES_HOLD) {
                const float off = length(at(side == 0 ? "wrist.L" : "wrist.R") - hands[side].m_wrist.translation);
                m_flaws.m_hands = std::max(m_flaws.m_hands, off);
            }
        }
        const float shins = between(at("lowerleg01.L"), at("foot.L"), at("lowerleg01.R"), at("foot.R"));
        const float left = between(at("upperleg01.L"), at("lowerleg01.L"), at("lowerleg01.R"), at("foot.R"));
        const float right = between(at("upperleg01.R"), at("lowerleg01.R"), at("lowerleg01.L"), at("foot.L"));
        m_flaws.m_legs = std::max({m_flaws.m_legs, SHINS - shins, THIGH_AND_SHIN - std::min(left, right)});
    }

    /// How deep `place` is in the obstacle.
    [[nodiscard]] float inside(const Vec3& place) const {
        return std::min({m_obstacle.m_height - place.y, place.z, m_obstacle.m_depth - place.z});
    }

    const Creator::BodySpace& m_space = Creator::Testing::bodySpace();
    Obstacle m_obstacle{};
    Creator::BodyShape m_body;
    RoamingWorld m_world;
    std::shared_ptr<Creator::Animator> m_animator;
    std::unique_ptr<Roamer> m_roamer;
    Flaws m_flaws;
    /// For how long each hand has been holding on, in seconds.
    std::array<float, 2> m_held{};
    /// Where the joints are, and where they were one frame and two frames ago.
    std::vector<Vec3> m_now;
    std::vector<Vec3> m_before;
    std::vector<Vec3> m_earlier;
};

TEST_P(ObstacleCourseTest, GetsPastItHoweverItComes) {
    for (const Approach& approach : APPROACHES) {
        SCOPED_TRACE(approach.m_name);
        come(approach);
        const Vec3 place = m_roamer->standing().m_place;
        if (!canGetPast()) {
            EXPECT_LT(place.z, 0.0f);
            EXPECT_NEAR(place.y, 0.0f, 0.05f);
        } else if (m_obstacle.m_depth < ONTO_FROM) {
            EXPECT_GT(place.z, m_obstacle.m_depth);
        } else {
            EXPECT_GT(place.z, 0.0f);
            EXPECT_NEAR(place.y, m_obstacle.m_height, 0.05f);
        }
        EXPECT_LT(m_flaws.m_jolt, HARDEST_JOLT);
        EXPECT_LT(m_flaws.m_inside, DEEPEST);
        EXPECT_LT(m_flaws.m_legs, DEEPEST_LEG);
        EXPECT_LT(m_flaws.m_hands, std::get<Person>(GetParam()).m_reaches);
        EXPECT_LT(m_flaws.m_folded, MOST_FOLDED);
        EXPECT_GT(m_flaws.m_ankle, NEAREST_ANKLE);
    }
}

std::string nameOf(const testing::TestParamInfo<std::tuple<Person, Obstacle>>& info) {
    const auto& [person, obstacle] = info.param;
    const auto centimetres = [](float metres) { return std::to_string(std::lround(metres * 100.0f)); };
    return std::string(person.m_name) + "At" + centimetres(obstacle.m_height) + "High" + centimetres(obstacle.m_depth) +
           "Deep";
}

INSTANTIATE_TEST_SUITE_P(
    EverybodyAtEverything,
    ObstacleCourseTest,
    testing::Combine(
        testing::Values(
            Person{"short", 155.0f, -0.3f, 0.0f, 0.08f},
            Person{"average", 178.0f, 0.0f, 0.0f, 0.08f},
            Person{"tall", 196.0f, 0.0f, 0.3f, 0.17f},
            Person{"heavy", 172.0f, 1.0f, 0.0f, 0.08f}),
        testing::Values(
            Obstacle{0.35f, 0.1f},
            Obstacle{0.5f, 0.06f},
            Obstacle{0.5f, 0.5f},
            Obstacle{0.75f, 0.3f},
            Obstacle{0.95f, 0.3f},
            Obstacle{0.95f, 0.7f},
            Obstacle{1.2f, 0.3f},
            Obstacle{0.4f, 3.0f},
            Obstacle{0.6f, 3.0f},
            Obstacle{0.9f, 3.0f},
            Obstacle{1.3f, 3.0f},
            Obstacle{1.7f, 3.0f},
            Obstacle{1.95f, 3.0f})),
    nameOf);

}  // namespace
}  // namespace MakersDozen::Roaming
