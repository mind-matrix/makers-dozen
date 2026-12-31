#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <tuple>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Roaming/Roamer.h"
#include "MakersDozen/Tumbling/Tumbler.h"
#include "RoamingWorld.h"
#include "TumblingFixture.h"

namespace MakersDozen::Tumbling {
namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;
using Stage = Tumbler::Stage;

constexpr float FRAME = 1.0f / 60.0f;
constexpr std::uint8_t FALLS_ON = 3;
constexpr std::uint8_t WALKS_ON = 4;
constexpr float LONGEST = 14.0f;

/// Someone who stands on level ground, falls and gets up again.
class Falling final {
public:
    explicit Falling(const Creator::CharacterRecipe& recipe, float drop = 0.0f) : m_person(recipe) {
        Junk::Physics::PhysicsWorld& physics = m_world.physics();
        if (drop > 0.0f) {
            m_world.addBox({0.0f, 0.5f * drop, -3.0f}, {2.0f, 0.5f * drop, 3.0f});
        }
        physics.setLayersCollide(FALLS_ON, WALKS_ON, false);
        const float legs = m_person.animator().legLength();
        m_roamer = Roaming::Roamer::create(
            Roaming::roamingMotion(),
            physics,
            {.m_legLength = legs, .m_height = m_person.body().m_height, .m_layer = WALKS_ON},
            {.m_place = {0.0f, drop, -0.15f}});
        m_tumbler = Tumbler::create(TestFaller::space(), Roaming::motionLibrary(), physics, FALLS_ON);
        m_tumbler->setBody(m_person.body(), m_person.ground(), legs);
        animator().steer(*m_roamer, m_roamer->floor());
    }

    /// Walks as `wish` says for `seconds`.
    void walk(float seconds, const Roaming::RoamWish& wish) {
        for (float gone = 0.0f; gone < seconds; gone += FRAME) {
            m_roamer->advance(FRAME, wish);
            std::ignore = m_world.physics().step(FRAME);
            animator().setPlace(m_roamer->place());
            animator().advance(FRAME);
            m_tumbler->watch(animator(), FRAME);
        }
        m_joints = m_person.joints();
    }

    [[nodiscard]] bool fall(const Vec3& push) {
        const bool falls = m_tumbler->fall(animator(), push);
        animator().steer(*m_tumbler, m_roamer->floor());
        return falls;
    }

    /// Goes on until the character is at `stage`. Returns whether it came to that.
    bool goTo(Stage stage) {
        for (float gone = 0.0f; gone < LONGEST && m_tumbler->stage() != stage; gone += FRAME) {
            step();
        }
        return m_tumbler->stage() == stage;
    }

    void step() {
        if (m_tumbler->stage() == Stage::LYING) {
            m_rises = m_roamer->rise({.m_hips = m_tumbler->hips(), .m_joints = m_tumbler->joints()});
            m_tumbler->rise(*m_roamer, m_roamer->place());
        }
        if (m_tumbler->stage() == Stage::RISING) {
            m_roamer->advance(FRAME, {});
            m_tumbler->setGoal(m_roamer->place());
        }
        m_tumbler->advance(FRAME);
        m_tumbler->beforeStep();
        std::ignore = m_world.physics().step(FRAME);
        const Vec3 above = m_tumbler->hips().translation + Vec3{0.0f, 0.1f, 0.0f};
        m_tumbler->afterSteps(1.0f, m_roamer->floor().under(above).m_height, FRAME);
        animator().setPlace(m_tumbler->place());
        animator().advance(FRAME);

        const std::vector<Transform> joints = m_person.joints();
        for (std::size_t joint = 0; joint < joints.size(); ++joint) {
            const float speed = length(joints[joint].translation - m_joints[joint].translation) / FRAME;
            m_fastest = std::max(m_fastest, speed);
        }
        m_joints = joints;
        m_beyond = std::max(m_beyond, Roaming::motionLibrary().limits().beyond(animator().locals()));
        if (++m_steps % 10 == 0 && m_tumbler->stage() != Stage::FALLING) {
            m_deepest = std::min(m_deepest, m_person.lowestSkin());
        }
    }

    [[nodiscard]] Creator::Animator& animator() const {
        return m_person.animator();
    }
    [[nodiscard]] Tumbler& tumbler() const {
        return *m_tumbler;
    }
    [[nodiscard]] const Roaming::Roamer& roamer() const {
        return *m_roamer;
    }
    [[nodiscard]] bool rises() const {
        return m_rises;
    }
    /// Where `joint` is in the world.
    [[nodiscard]] Vec3 at(const std::string& joint) const {
        return m_joints[TestFaller::jointOf(joint)].translation;
    }
    /// The fastest that a joint has been since the fall, in metres a second.
    [[nodiscard]] float fastest() const {
        return m_fastest;
    }
    /// How far joints have been turned beyond what people can do.
    [[nodiscard]] float beyond() const {
        return m_beyond;
    }
    /// How low the skin has been since the character lay down.
    [[nodiscard]] float deepest() const {
        return m_deepest;
    }

private:
    Roaming::RoamingWorld m_world;
    TestFaller m_person;
    std::unique_ptr<Roaming::Roamer> m_roamer;
    std::unique_ptr<Tumbler> m_tumbler;
    std::vector<Transform> m_joints;
    bool m_rises = false;
    int m_steps = 0;
    float m_fastest = 0.0f;
    float m_beyond = 0.0f;
    float m_deepest = 0.0f;
};

Vec3 pushed(float degrees, float speed) {
    const float angle = degrees * std::numbers::pi_v<float> / 180.0f;
    return {speed * std::sin(angle), 0.0f, speed * std::cos(angle)};
}

struct Fall {
    float m_degrees = 0.0f;
    Creator::CharacterRecipe m_recipe{};
};

class EveryFallTest : public testing::TestWithParam<Fall> {};

TEST_P(EveryFallTest, EndsUpStandingAgain) {
    Falling person(GetParam().m_recipe);
    person.walk(0.5f, {});
    ASSERT_TRUE(person.fall(pushed(GetParam().m_degrees, 2.0f)));
    ASSERT_TRUE(person.goTo(Stage::LYING));
    EXPECT_LT(person.at("head").y, 0.45f);
    EXPECT_LT(person.at("root").y, 0.45f);
    ASSERT_TRUE(person.goTo(Stage::DONE));
    EXPECT_TRUE(person.rises());
    person.walk(5.0f, {});
    EXPECT_GT(person.at("head").y, person.at("root").y + 0.4f);
    EXPECT_NEAR(person.at("foot.L").y, person.at("foot.R").y, 0.05f);

    EXPECT_LT(person.beyond(), 0.01f);
    EXPECT_LT(person.fastest(), 14.0f);
    EXPECT_GT(person.deepest(), -0.10f);
}

INSTANTIATE_TEST_SUITE_P(
    Pushes,
    EveryFallTest,
    testing::Values(
        Fall{.m_degrees = 0.0f},
        Fall{.m_degrees = 90.0f},
        Fall{.m_degrees = 180.0f},
        Fall{.m_degrees = 225.0f},
        Fall{.m_degrees = 0.0f, .m_recipe = {.m_heightCentimetres = 150.0f, .m_weight = 0.2f}},
        Fall{.m_degrees = 180.0f, .m_recipe = {.m_heightCentimetres = 165.0f, .m_weight = 0.95f}},
        Fall{.m_degrees = 90.0f, .m_recipe = {.m_heightCentimetres = 200.0f, .m_muscle = 1.0f}}));

TEST(TumblerTest, GoesTheWayItIsPushed) {
    for (const float degrees : {0.0f, 180.0f}) {
        Falling person({});
        person.walk(0.5f, {});
        const Vec3 stood = person.at("root");
        ASSERT_TRUE(person.fall(pushed(degrees, 2.0f)));
        ASSERT_TRUE(person.goTo(Stage::LYING));
        EXPECT_GT(dot(person.at("root") - stood, pushed(degrees, 1.0f)), 0.15f) << degrees;
    }
}

TEST(TumblerTest, KeepsItsSpeedWhenItFallsOutOfARun) {
    Falling person({});
    person.walk(2.0f, {.m_way = {0.0f, 0.0f, 1.0f}, .m_runs = true});
    const Vec3 ran = person.at("root");
    ASSERT_TRUE(person.fall(pushed(0.0f, 1.0f)));
    ASSERT_TRUE(person.goTo(Stage::LYING));
    EXPECT_GT(person.at("root").z - ran.z, 0.5f);
}

TEST(TumblerTest, FallsDownFromABlock) {
    Falling person({}, 2.0f);
    person.walk(0.3f, {});
    ASSERT_TRUE(person.fall(pushed(0.0f, 2.5f)));
    ASSERT_TRUE(person.goTo(Stage::DONE));
    EXPECT_NEAR(person.roamer().place().m_position.y, 0.0f, 0.05f);
    EXPECT_GT(person.deepest(), -0.10f);
}

TEST(TumblerTest, IsUpAgainAtOnceWhenStopped) {
    Falling person({});
    person.walk(0.2f, {});
    EXPECT_FALSE(person.tumbler().isTumbling());
    ASSERT_TRUE(person.fall(pushed(0.0f, 2.0f)));
    EXPECT_TRUE(person.tumbler().isTumbling());
    person.tumbler().stop();
    EXPECT_FALSE(person.tumbler().isTumbling());
    EXPECT_EQ(person.tumbler().stage(), Stage::UP);
}

}  // namespace
}  // namespace MakersDozen::Tumbling
