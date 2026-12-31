#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "ArrayFileBuilder.h"
#include "CreatorTestData.h"
#include "Junk/Core/Quat.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/LimbGuard.h"
#include "MakersDozen/Creator/SteeredMotion.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::conjugate;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;

Soles solesFor(const BodyShape& body) {
    const auto ankle = [&](const char* joint) { return body.m_joints[Testing::bodySpace().findJoint(joint).value()]; };
    return solesOf(body.m_surface.m_positions, {ankle("foot.L"), ankle("foot.R")});
}

class AnimatorTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_NE(m_animator, nullptr);
        m_animator->setBody(m_body, solesFor(m_body), {});
    }

    void run(float seconds) {
        for (float passed = 0.0f; passed < seconds; passed += FRAME) {
            m_animator->advance(FRAME);
        }
    }

    [[nodiscard]] std::size_t clip(const char* name) const {
        return m_library->findClip(name).value();
    }

    [[nodiscard]] Vec3 placeOf(const char* joint) const {
        return m_animator->globals()[Testing::bodySpace().findJoint(joint).value()].translation;
    }

    [[nodiscard]] static std::size_t toesOf(const std::string& side) {
        return Testing::bodySpace().findJoint("toe2-1" + side).value();
    }

    /// The height of the lowest place of the sole of `side`.
    [[nodiscard]] float lowestOf(const BodyShape& body, const std::string& side) const {
        const std::size_t ankle = Testing::bodySpace().findJoint("foot" + side).value();
        const std::size_t toes = toesOf(side);
        float lowest = 1.0f;
        const Soles soles = solesFor(body);
        for (const Vec3& point : soles.m_points[side == ".L" ? 0 : 1]) {
            const std::size_t joint = point.z > body.m_joints[toes].z ? toes : ankle;
            const Transform& posed = m_animator->globals()[joint];
            lowest = std::min(lowest, transformPoint(posed, point - body.m_joints[joint]).y);
        }
        return lowest;
    }

    /// An animator with the moves for the items of the application besides `m_library`'s own clips.
    [[nodiscard]] std::unique_ptr<Animator> withItemMoves() {
        if (!m_library->add(*m_moves)) {
            return nullptr;
        }
        std::unique_ptr<Animator> animator = Animator::create(Testing::bodySpace(), *m_library);
        animator->setBody(m_body, solesFor(m_body), {});
        return animator;
    }

    static void advance(Animator& animator, float seconds) {
        for (float passed = 0.0f; passed < seconds; passed += FRAME) {
            animator.advance(FRAME);
        }
    }

    const BodyShape m_body = Testing::bodySpace().shape({});
    const std::unique_ptr<ArrayFile> m_moves = ArrayFile::create(Testing::readData("items/moves.mdca"));
    const std::unique_ptr<ArrayFile> m_file = ArrayFile::create(Testing::readData("motion.mdca"));
    const std::unique_ptr<MotionLibrary> m_library = MotionLibrary::create(*m_file, Testing::bodySpace());
    const std::unique_ptr<Animator> m_animator = Animator::create(Testing::bodySpace(), *m_library);
};

/// Someone in the air who has the left foot, node `ankle`, in front.
class RaisedLeg final : public SteeredMotionInterface {
public:
    explicit RaisedLeg(std::size_t ankle) : m_ankle(ankle) {
    }
    void sample(std::span<Transform> pose) const override {
        pose[m_ankle].translation = {0.0f, 0.2f, 0.5f};
    }
    [[nodiscard]] std::uint32_t momentIn(float) const override {
        return 0;
    }
    void sampleMoment(std::uint32_t, std::span<Transform> pose) const override {
        sample(pose);
    }
    [[nodiscard]] float footing() const override {
        return 0.0f;
    }
    [[nodiscard]] std::array<SteeredHand, 2> hands() const override {
        return {};
    }

private:
    std::size_t m_ankle;
};

class LevelFloor final : public FloorInterface {
public:
    [[nodiscard]] FloorSpot under(const Vec3&) const override {
        return {};
    }
};

/// Someone in the air whose right foot stands on `foot` and whose left hand closes.
class StandingOnPeg final : public SteeredMotionInterface {
public:
    StandingOnPeg(const Transform& foot, const FingerTurns& fingers) : m_foot(foot), m_fingers(fingers) {
    }
    void sample(std::span<Transform>) const override {
    }
    [[nodiscard]] std::uint32_t momentIn(float) const override {
        return 0;
    }
    void sampleMoment(std::uint32_t, std::span<Transform>) const override {
    }
    [[nodiscard]] float footing() const override {
        return 0.0f;
    }
    [[nodiscard]] std::array<SteeredHand, 2> hands() const override {
        return {SteeredHand{.m_grasp = 1.0f, .m_fingers = m_fingers}, SteeredHand{}};
    }
    [[nodiscard]] std::array<SteeredFoot, 2> feet() const override {
        return {SteeredFoot{}, SteeredFoot{.m_share = 1.0f, .m_ball = m_foot}};
    }

private:
    Transform m_foot;
    FingerTurns m_fingers;
};

TEST_F(AnimatorTest, StandsOnWhatASteeredMotionHasUnderAFoot) {
    const Transform ball{
        .translation = {-0.15f, 0.35f, 0.60f}, .rotation = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -0.4f)};
    const StandingOnPeg motion(ball, {});
    const LevelFloor floor;
    m_animator->play(clip("idle"), true);
    m_animator->steer(motion, floor);
    run(1.0f);

    const std::size_t ankle = Testing::bodySpace().findJoint("foot.R").value();
    const Transform& foot = m_animator->globals()[ankle];
    EXPECT_GT(std::abs(dot(foot.rotation, ball.rotation)), 0.9999f);
    const Vec3 fromBall = rotate(conjugate(ball.rotation), foot.translation - ball.translation);
    EXPECT_GT(fromBall.y, 0.04f);
    EXPECT_LT(fromBall.y, 0.12f);
    EXPECT_LT(fromBall.z, -0.05f);
    EXPECT_NEAR(fromBall.x, 0.0f, 0.05f);
    EXPECT_LT(placeOf("foot.L").y, 0.2f);
}

/// Someone who goes about and holds the left foot, node `ankle`, as high as `raised` leg lengths and `ahead` of where
/// it stands.
class RaisedFoot final : public SteeredMotionInterface {
public:
    RaisedFoot(std::size_t ankle, float raised, float ahead = 0.0f) : m_ankle(ankle), m_raised(raised), m_ahead(ahead) {
    }
    void raise(float raised) {
        m_raised = raised;
    }
    void sample(std::span<Transform> pose) const override {
        pose[m_ankle].translation.y += m_raised;
        pose[m_ankle].translation.z += m_ahead;
    }
    [[nodiscard]] std::uint32_t momentIn(float) const override {
        return 0;
    }
    void sampleMoment(std::uint32_t, std::span<Transform> pose) const override {
        sample(pose);
    }
    [[nodiscard]] float footing() const override {
        return 1.0f;
    }
    [[nodiscard]] std::array<SteeredHand, 2> hands() const override {
        return {};
    }

private:
    std::size_t m_ankle;
    float m_raised;
    float m_ahead;
};

/// A floor with a step up of `height` whose edge is at `edge` along z.
class SteppedFloor final : public FloorInterface {
public:
    SteppedFloor(float edge, float height) : m_edge(edge), m_height(height) {
    }
    [[nodiscard]] FloorSpot under(const Vec3& place) const override {
        return {.m_height = place.z > m_edge ? m_height : 0.0f};
    }

private:
    float m_edge;
    float m_height;
};

TEST_F(AnimatorTest, StepsOntoAStepThatItsToesWouldRunInto) {
    constexpr float STEP = 0.17f;
    const std::size_t toes = toesOf(".L");
    RaisedFoot motion(m_library->rig().m_ankles[0], 0.0f);
    const LevelFloor level;
    m_animator->play(clip("idle"), true);
    m_animator->steer(motion, level);
    run(1.0f);
    const float stood = m_animator->globals()[toes].translation.z;

    const SteppedFloor floor(stood + 0.02f, STEP);
    m_animator->steer(motion, floor);
    for (float raised = 0.3f; raised > 0.0f; raised -= 0.02f) {
        motion.raise(raised);
        m_animator->advance(FRAME);
    }
    motion.raise(0.0f);
    run(1.0f);

    const float stands = m_animator->globals()[toes].translation.z;
    EXPECT_GT(stands, stood + 0.01f);
    EXPECT_LT(stands, stood + 0.08f);
    EXPECT_GT(lowestOf(m_body, ".L"), STEP - 0.02f);
}

TEST_F(AnimatorTest, RaisesAFootNoCloserToTheHipThanALegFolds) {
    const BodySpace& space = Testing::bodySpace();
    const std::size_t ankle = space.findJoint("foot.L").value();
    const RaisedFoot motion(m_library->rig().m_ankles[0], 0.3f);
    const SteppedFloor floor(-10.0f, 0.55f);
    m_animator->play(clip("idle"), true);
    m_animator->steer(motion, floor);
    run(1.0f);

    const Vec3 hip = placeOf("upperleg01.L");
    const Vec3 knee = placeOf("lowerleg01.L");
    const float leg = m_body.m_joints[space.findJoint("upperleg01.L").value()].y - m_body.m_joints[ankle].y;
    EXPECT_GT(length(placeOf("foot.L") - hip), 0.45f * leg);
    EXPECT_GT(knee.z, 0.5f * (hip.z + placeOf("foot.L").z));
}

TEST_F(AnimatorTest, RaisesAFootAheadNoHigherThanTheHip) {
    const RaisedFoot motion(m_library->rig().m_ankles[0], 0.5f, 0.8f);
    const SteppedFloor floor(-10.0f, 0.9f);
    m_animator->play(clip("idle"), true);
    m_animator->steer(motion, floor);
    run(1.0f);

    EXPECT_LT(placeOf("foot.L").y, placeOf("upperleg01.L").y);
    EXPECT_GT(placeOf("lowerleg01.L").z, placeOf("upperleg01.L").z);
}

/// Someone in the air whose hips are `m_under` leg lengths under where they are at rest.
class LoweredHips final : public SteeredMotionInterface {
public:
    explicit LoweredHips(float under) : m_under(under) {
    }
    void sample(std::span<Transform> pose) const override {
        pose[0].translation.y = -m_under;
    }
    [[nodiscard]] std::uint32_t momentIn(float) const override {
        return 0;
    }
    void sampleMoment(std::uint32_t, std::span<Transform> pose) const override {
        sample(pose);
    }
    [[nodiscard]] float footing() const override {
        return 0.0f;
    }
    [[nodiscard]] std::array<SteeredHand, 2> hands() const override {
        return {};
    }

private:
    float m_under;
};

TEST_F(AnimatorTest, LaysHandsOnTheFloorThatWouldReachIntoIt) {
    const LevelFloor floor;
    const auto lowestFinger = [&] {
        float lowest = 1.0f;
        for (const char* joint : {"finger2-3.L", "finger3-3.L", "finger4-3.L", "finger2-3.R", "finger3-3.R"}) {
            lowest = std::min(lowest, placeOf(joint).y);
        }
        return lowest;
    };
    m_animator->play(clip("idle"), true);
    const LoweredHips high(0.4f);
    m_animator->steer(high, floor);
    run(1.0f);
    const float over = lowestFinger();
    ASSERT_GT(over, 0.05f);
    EXPECT_FALSE(m_animator->contacts().m_hands[0].has_value());

    const LoweredHips low(0.4f + (over + 0.08f) / m_animator->legLength());
    m_animator->steer(low, floor);
    run(1.0f);
    EXPECT_GT(lowestFinger(), -0.005f);
    EXPECT_TRUE(m_animator->contacts().m_hands[0].has_value());
}

TEST_F(AnimatorTest, TellsWhichFootOfASteeredMotionStands) {
    const Transform ball{.translation = {-0.15f, 0.35f, 0.60f}};
    const StandingOnPeg motion(ball, {});
    const LevelFloor floor;
    m_animator->play(clip("idle"), true);
    EXPECT_FALSE(m_animator->contacts().m_feet[1].has_value());
    m_animator->steer(motion, floor);
    run(1.0f);
    const Contacts contacts = m_animator->contacts();
    EXPECT_FALSE(contacts.m_feet[0].has_value());
    ASSERT_TRUE(contacts.m_feet[1].has_value());
    EXPECT_LT(length(contacts.m_feet[1]->translation - ball.translation), 0.04f);
}

TEST_F(AnimatorTest, ClosesAHandOfASteeredMotionThatReachesForNothing) {
    const std::unique_ptr<ArrayFile> holds = ArrayFile::create(Testing::readData("holds.mdca"));
    const std::unique_ptr<HandGrasps> grasps = HandGrasps::create(*holds, Testing::bodySpace());
    const FingerTurns fist = grasps->held(grasps->find("fist").value(), Hand::LEFT, 1.0f);
    const StandingOnPeg motion({.translation = {-0.15f, 0.35f, 0.60f}}, fist);
    const LevelFloor floor;
    m_animator->play(clip("idle"), true);
    run(0.5f);
    const std::size_t finger = Testing::bodySpace().findJoint("finger2-2.L").value();
    const Quat before = m_animator->locals()[finger].rotation;
    m_animator->steer(motion, floor);
    run(1.0f);
    EXPECT_LT(std::abs(dot(m_animator->locals()[finger].rotation, before)), 0.99f);
}

TEST_F(AnimatorTest, KeepsTheLegsOfASteeredMotionWhenMovesForItemsAreAdded) {
    const RaisedLeg motion(m_library->rig().m_ankles[0]);
    const LevelFloor floor;
    m_animator->play(clip("idle"), true);
    m_animator->steer(motion, floor);
    run(0.5f);
    const Vec3 before = placeOf("foot.L");
    ASSERT_GT(before.z - placeOf("foot.R").z, 0.3f);
    ASSERT_TRUE(m_library->add(*m_moves));
    m_animator->playOver(clip("rifleCarry"), true);
    run(1.0f);
    EXPECT_LT(length(placeOf("foot.L") - before), 0.02f);
}

TEST_F(AnimatorTest, StandsWithBothFeetOnTheGround) {
    m_animator->play(clip("idle"), true);
    run(2.0f);

    for (const char* foot : {"foot.L", "foot.R"}) {
        const float atRest = m_body.m_joints[Testing::bodySpace().findJoint(foot).value()].y;
        EXPECT_NEAR(placeOf(foot).y, atRest, 0.015f) << foot;
    }
}

TEST_F(AnimatorTest, LiftsOneFootAfterTheOtherWhenWalking) {
    m_animator->play(clip("walk"), true);
    run(0.5f);
    float highestLeft = 0.0f;
    float highestRight = 0.0f;
    float lowest = 1.0f;
    for (int frame = 0; frame < 120; ++frame) {
        m_animator->advance(FRAME);
        highestLeft = std::max(highestLeft, placeOf("foot.L").y);
        highestRight = std::max(highestRight, placeOf("foot.R").y);
        lowest = std::min({lowest, placeOf("foot.L").y, placeOf("foot.R").y});
    }
    const float atRest = m_body.m_joints[Testing::bodySpace().findJoint("foot.L").value()].y;

    EXPECT_GT(highestLeft, atRest + 0.05f);
    EXPECT_GT(highestRight, atRest + 0.05f);
    EXPECT_GT(lowest, atRest - 0.03f);
}

TEST_F(AnimatorTest, KeepsTheSolesOnTheFloor) {
    CharacterRecipe tall;
    tall.m_heightCentimetres = 198.0f;
    for (const CharacterRecipe& recipe : {CharacterRecipe{}, tall}) {
        const BodyShape body = Testing::bodySpace().shape(recipe);
        m_animator->setBody(body, solesFor(body), {});
        for (const char* name : {"idle", "walk", "punch"}) {
            m_animator->play(clip(name), true);
            run(0.5f);
            for (int frame = 0; frame < 120; ++frame) {
                m_animator->advance(FRAME);
                const float left = lowestOf(body, ".L");
                const float right = lowestOf(body, ".R");
                EXPECT_NEAR(std::min(left, right), solesFor(body).ground(), 0.004f) << name << " " << frame;
            }
        }
    }
}

TEST_F(AnimatorTest, PunchesWithClosedFists) {
    m_animator->play(clip("punch"), true);
    run(0.5f);
    for (int frame = 0; frame < 60; ++frame) {
        m_animator->advance(FRAME);
        for (const std::string side : {".L", ".R"}) {
            for (const std::string finger : {"2", "3", "4", "5"}) {
                const std::string name = "finger" + finger;
                const Vec3 hand = normalize(placeOf((name + "-1" + side).c_str()) - placeOf(("wrist" + side).c_str()));
                const Vec3 end =
                    normalize(placeOf((name + "-3" + side).c_str()) - placeOf((name + "-2" + side).c_str()));
                EXPECT_LT(dot(hand, end), -0.7f) << name << side << " " << frame;
            }
        }
    }
}

TEST_F(AnimatorTest, KeepsTheFingersBesideEachOther) {
    constexpr float FINGERS_APART = 0.010f;
    constexpr int PLACES = 5;
    const auto boneOf = [&](int finger, int joint, const std::string& side) {
        const std::string name = "finger" + std::to_string(finger) + "-";
        return std::array{
            placeOf((name + std::to_string(joint) + side).c_str()),
            placeOf((name + std::to_string(joint + 1) + side).c_str())};
    };
    for (const char* name : {"idle", "walk", "run", "wave", "clap", "jump", "punch", "kick"}) {
        m_animator->play(clip(name), true);
        for (int moment = 0; moment < 30; ++moment) {
            run(0.07f);
            float closest = 1.0f;
            for (const std::string side : {".L", ".R"}) {
                for (int finger = 2; finger < 5; ++finger) {
                    for (const auto& [own, others] : {std::pair{1, 1}, {1, 2}, {2, 1}, {2, 2}}) {
                        const std::array bone = boneOf(finger, own, side);
                        const std::array other = boneOf(finger + 1, others, side);
                        for (int at = 0; at < PLACES * PLACES; ++at) {
                            const float along = static_cast<float>(at % PLACES) / (PLACES - 1);
                            const float across = static_cast<float>(at / PLACES) / (PLACES - 1);
                            closest = std::min(
                                closest, length(lerp(bone[0], bone[1], along) - lerp(other[0], other[1], across)));
                        }
                    }
                }
            }
            ASSERT_GT(closest, FINGERS_APART) << name << " " << moment;
        }
    }
}

TEST_F(AnimatorTest, KeepsAStandingFootInOnePlace) {
    m_animator->play(clip("walk"), true);
    run(0.5f);
    Vec3 before = placeOf("toe2-1.L");
    float furthest = 0.0f;
    int standing = 0;
    for (int frame = 0; frame < 180; ++frame) {
        m_animator->advance(FRAME);
        const Vec3 now = placeOf("toe2-1.L");
        const float belt = m_animator->speed() * FRAME;
        if (std::max(now.y, before.y) < m_body.m_joints[toesOf(".L")].y + 0.002f) {
            furthest = std::max(furthest, std::hypot(now.x - before.x, now.z - before.z + belt));
            ++standing;
        }
        before = now;
    }

    EXPECT_GT(standing, 60);
    EXPECT_LT(furthest, 0.006f);
}

TEST_F(AnimatorTest, KeepsEveryJointWithinItsLimits) {
    for (const char* name : {"idle", "clap", "run", "jump", "walk", "punch", "idle", "kick", "run", "wave"}) {
        m_animator->play(clip(name), true);
        for (int frame = 0; frame < 90; ++frame) {
            m_animator->advance(FRAME);
            ASSERT_LT(m_library->limits().beyond(m_animator->locals()), 0.01f) << name << " " << frame;
        }
    }
}

TEST_F(AnimatorTest, LeansToNeitherSide) {
    for (const char* name : {"idle", "walk", "run"}) {
        m_animator->play(clip(name), true);
        run(0.5f);
        Vec3 trunk{};
        const int frames = static_cast<int>(std::lround(m_library->duration(clip(name)) / FRAME));
        for (int frame = 0; frame < frames; ++frame) {
            m_animator->advance(FRAME);
            trunk = trunk + normalize(placeOf("neck01") - placeOf("spine05"));
        }

        EXPECT_LT(std::abs(std::atan2(trunk.x, trunk.y)), 0.02f) << name;
    }
}

TEST_F(AnimatorTest, LetsTheArmsHangWhenStanding) {
    m_animator->play(clip("idle"), true);
    run(1.0f);

    for (const char* side : {".L", ".R"}) {
        const std::string end(side);
        const Vec3 shoulder = placeOf(("upperarm01" + end).c_str());
        const Vec3 elbow = placeOf(("lowerarm01" + end).c_str());
        const Vec3 wrist = placeOf(("wrist" + end).c_str());
        const float drop = shoulder.y - wrist.y;
        EXPECT_LT(std::abs(elbow.x - shoulder.x), 0.10f) << side;
        EXPECT_LT(std::abs(wrist.x - shoulder.x), 0.15f) << side;
        EXPECT_GT(drop, 0.95f * (length(elbow - shoulder) + length(wrist - elbow))) << side;
    }
}

TEST_F(AnimatorTest, KeepsTheArmsOfAWideBodyOutOfIt) {
    CharacterRecipe recipe;
    recipe.m_weight = 1.0f;
    const BodyShape wide = Testing::bodySpace().shape(recipe);
    const std::unique_ptr<LimbGuard> guard = LimbGuard::create(Testing::bodySpace());
    guard->measure(wide, {});
    m_animator->setBody(wide, solesFor(wide), {});
    for (const char* name : {"idle", "walk", "run"}) {
        m_animator->play(clip(name), true);
        run(0.5f);
        for (int frame = 0; frame < 60; ++frame) {
            m_animator->advance(FRAME);
            for (const char* joint : {"lowerarm01.L", "wrist.L", "lowerarm01.R", "wrist.R"}) {
                const GuardedBall ball{.m_centre = placeOf(joint), .m_radius = guard->girth().m_wrist};
                EXPECT_LT(length(guard->wayOut(m_animator->globals(), ball)), 0.012f) << name << " " << joint;
            }
        }
    }
}

TEST_F(AnimatorTest, LetsAClipTouchTheBodyWhereItMay) {
    const auto copied = [&]<typename T>(const char* array, T) {
        const std::span<const T> values = m_file->array<T>(array);
        return std::vector<T>(values.begin(), values.end());
    };
    const std::vector<float> ankles = copied("idleAnkles", float{});
    const std::unique_ptr<ArrayFile> touching = Testing::ArrayFileBuilder()
                                                    .addText("clips", "touch")
                                                    .add("rate", copied("rate", float{}))
                                                    .add("loops", std::vector<std::uint8_t>{1})
                                                    .add("joints", copied("joints", std::uint16_t{}))
                                                    .add("touchTurns", copied("idleTurns", std::int16_t{}))
                                                    .add("touchPelvis", copied("idlePelvis", float{}))
                                                    .add("touchAnkles", ankles)
                                                    .add("touchFree", std::vector<float>(ankles.size() / 3, 1.0f))
                                                    .build();
    ASSERT_TRUE(m_library->add(*touching));
    const std::unique_ptr<Animator> animator = Animator::create(Testing::bodySpace(), *m_library);
    CharacterRecipe recipe;
    recipe.m_weight = 1.0f;
    const BodyShape wide = Testing::bodySpace().shape(recipe);
    const std::unique_ptr<LimbGuard> guard = LimbGuard::create(Testing::bodySpace());
    guard->measure(wide, {});
    animator->setBody(wide, solesFor(wide), {});
    const auto deepest = [&](const char* name) {
        animator->play(clip(name), true);
        for (int frame = 0; frame < 60; ++frame) {
            animator->advance(FRAME);
        }
        float most = 0.0f;
        for (const char* joint : {"finger1-3.L", "finger2-3.L", "finger5-3.L", "finger1-3.R", "finger2-3.R"}) {
            const Vec3 place = animator->globals()[Testing::bodySpace().findJoint(joint).value()].translation;
            most = std::max(most, length(guard->wayOut(animator->globals(), {.m_centre = place, .m_radius = 0.006f})));
        }
        return most;
    };

    const float kept = deepest("idle");
    EXPECT_EQ(animator->handFreedom(0), 0.0f);
    const float free = deepest("touch");
    EXPECT_EQ(animator->handFreedom(0), 1.0f);

    EXPECT_LT(kept, 0.005f);
    EXPECT_GT(free, 0.01f);
}

TEST_F(AnimatorTest, LetsAnArmPlayAClipOfItsOwn) {
    const std::unique_ptr<Animator> plain = Animator::create(Testing::bodySpace(), *m_library);
    plain->setBody(m_body, solesFor(m_body), {});
    Junk::Animation::Animator& player = m_animator->player();
    const auto layer = player.addLayer({.m_mask = m_library->partFrom("clavicle.R")});
    ASSERT_TRUE(layer.has_value());
    plain->play(clip("walk"), true);
    m_animator->play(clip("walk"), true);
    ASSERT_TRUE(player.play(*layer, static_cast<std::uint32_t>(clip("wave")), {.m_loop = false}));

    float highest = 0.0f;
    for (int frame = 0; frame < 120; ++frame) {
        plain->advance(FRAME);
        m_animator->advance(FRAME);
        highest = std::max(highest, placeOf("wrist.R").y - placeOf("upperarm01.R").y);
        for (const char* joint : {"foot.L", "foot.R", "wrist.L", "spine01"}) {
            const Vec3 usual = plain->globals()[Testing::bodySpace().findJoint(joint).value()].translation;
            ASSERT_LT(length(placeOf(joint) - usual), 1.0e-4f) << joint << " " << frame;
        }
    }

    EXPECT_GT(highest, 0.05f);
}

TEST_F(AnimatorTest, PlaysAClipOverAnotherUntilItIsStopped) {
    const std::unique_ptr<Animator> animator = withItemMoves();
    ASSERT_NE(animator, nullptr);
    const auto elbow = [&]() {
        const auto at = [&](const char* joint) {
            return animator->globals()[Testing::bodySpace().findJoint(joint).value()].translation;
        };
        return dot(normalize(at("upperarm01.R") - at("lowerarm01.R")), normalize(at("wrist.R") - at("lowerarm01.R")));
    };
    animator->play(clip("idle"), true);
    advance(*animator, 1.0f);
    const float hanging = elbow();

    animator->playOver(clip("swordHold"), true);
    advance(*animator, 1.0f);
    EXPECT_EQ(animator->clipOver(), clip("swordHold"));
    EXPECT_EQ(animator->clip(), clip("idle"));
    EXPECT_GT(elbow(), hanging + 0.3f);

    animator->stopOver();
    advance(*animator, 1.0f);
    EXPECT_FALSE(animator->clipOver().has_value());
    EXPECT_NEAR(elbow(), hanging, 0.05f);
}

TEST_F(AnimatorTest, GoesOnToTheNextClipWhenTheOneOverTheOthersEnds) {
    const std::unique_ptr<Animator> animator = withItemMoves();
    ASSERT_NE(animator, nullptr);
    animator->playOver(clip("swordDraw"), false, clip("swordHold"));
    advance(*animator, 0.5f * m_library->duration(clip("swordDraw")));
    EXPECT_EQ(animator->clipOver(), clip("swordDraw"));
    advance(*animator, m_library->duration(clip("swordDraw")));
    EXPECT_EQ(animator->clipOver(), clip("swordHold"));

    animator->playOver(clip("swordSheathe"), false);
    advance(*animator, m_library->duration(clip("swordSheathe")) + 1.0f);
    EXPECT_FALSE(animator->clipOver().has_value());
}

TEST_F(AnimatorTest, KeepsWalkingBeneathAClipForTheArms) {
    const std::unique_ptr<Animator> animator = withItemMoves();
    ASSERT_NE(animator, nullptr);
    animator->play(clip("walk"), true);
    animator->playOver(clip("swordHold"), true);
    advance(*animator, 1.0f);
    float lowest = 1.0f;
    float highest = -1.0f;
    for (int frame = 0; frame < 90; ++frame) {
        animator->advance(FRAME);
        const float ahead = animator->globals()[Testing::bodySpace().findJoint("foot.L").value()].translation.z;
        lowest = std::min(lowest, ahead);
        highest = std::max(highest, ahead);
    }
    EXPECT_GT(highest - lowest, 0.3f);
}

TEST_F(AnimatorTest, BringsAHandToWhereItsTaskTells) {
    m_animator->play(clip("idle"), true);
    run(1.0f);
    const Transform before = m_animator->wristsInClips()[1];
    const Vec3 goal = placeOf("upperarm01.R") + Vec3{0.02f, -0.12f, 0.40f};
    HandTask task{
        .m_hand = Hand::RIGHT,
        .m_reach = 1.0f,
        .m_to = {.m_place = {.translation = goal, .rotation = before.rotation}}};

    m_animator->setHands(std::span(&task, 1), {});
    run(0.5f);
    EXPECT_LT(length(placeOf("wrist.R") - goal), 0.005f);

    task.m_reach = 0.0f;
    m_animator->setHands(std::span(&task, 1), {});
    run(0.5f);
    EXPECT_LT(length(placeOf("wrist.R") - m_animator->wristsInClips()[1].translation), 1.0e-3f);
}

TEST_F(AnimatorTest, GoesOnWhenClipsAreAddedToItsLibrary) {
    m_animator->play(clip("walk"), true);
    run(1.0f);
    const std::vector<Transform> before(m_animator->globals().begin(), m_animator->globals().end());
    ASSERT_TRUE(m_library->add(*m_moves));

    m_animator->advance(FRAME);

    EXPECT_EQ(m_animator->clip(), clip("walk"));
    for (std::size_t joint = 0; joint < before.size(); ++joint) {
        ASSERT_LT(length(m_animator->globals()[joint].translation - before[joint].translation), 0.08f) << joint;
    }
    m_animator->playOver(clip("swordHold"), true);
    EXPECT_EQ(m_animator->clipOver(), clip("swordHold"));
}

TEST_F(AnimatorTest, KeepsTheFingersOutOfTheThighsOfAWideBody) {
    CharacterRecipe recipe;
    recipe.m_weight = 1.0f;
    const BodyShape wide = Testing::bodySpace().shape(recipe);
    const std::unique_ptr<LimbGuard> guard = LimbGuard::create(Testing::bodySpace());
    guard->measure(wide, {});
    m_animator->setBody(wide, solesFor(wide), {});
    for (const char* name : {"idle", "walk"}) {
        m_animator->play(clip(name), true);
        run(0.5f);
        for (int frame = 0; frame < 60; ++frame) {
            m_animator->advance(FRAME);
            for (const char* joint : {"finger1-3.L", "finger2-3.L", "finger5-3.L", "finger1-3.R", "finger2-3.R"}) {
                const GuardedBall ball{.m_centre = placeOf(joint), .m_radius = 0.006f};
                EXPECT_LT(length(guard->wayOut(m_animator->globals(), ball)), 0.005f) << name << " " << joint;
            }
        }
    }
}

TEST_F(AnimatorTest, SwingsTheArmsOfAWideBodyWithoutJerks) {
    CharacterRecipe recipe;
    recipe.m_weight = 1.0f;
    const BodyShape wide = Testing::bodySpace().shape(recipe);
    const auto hardest = [&](const BodyShape& body, const char* name) {
        m_animator->setBody(body, solesFor(body), {});
        m_animator->play(clip(name), true);
        run(0.5f);
        float most = 0.0f;
        for (const char* joint : {"wrist.L", "wrist.R", "finger1-3.L", "finger3-3.R"}) {
            std::array<Vec3, 3> places{};
            for (int frame = 0; frame < 200; ++frame) {
                m_animator->advance(FRAME);
                places = {places[1], places[2], placeOf(joint) - placeOf("spine01")};
                if (frame >= 2) {
                    most = std::max(most, length(places[2] - places[1] * 2.0f + places[0]) / (FRAME * FRAME));
                }
            }
        }
        return most;
    };
    for (const char* name : {"idle", "walk", "jump"}) {
        EXPECT_LT(hardest(wide, name), hardest(m_body, name) * 1.5f + 2.0f) << name;
    }
}

TEST_F(AnimatorTest, BringsThePalmsTogetherToClap) {
    m_animator->play(clip("clap"), false);
    run(1.0f);
    float nearest = 1.0f;
    float furthest = 0.0f;
    for (int frame = 0; frame < 60; ++frame) {
        m_animator->advance(FRAME);
        const Vec3 left = (placeOf("wrist.L") + placeOf("finger3-1.L")) * 0.5f;
        const Vec3 right = (placeOf("wrist.R") + placeOf("finger3-1.R")) * 0.5f;
        nearest = std::min(nearest, length(left - right));
        furthest = std::max(furthest, length(left - right));
    }

    EXPECT_LT(nearest, 0.06f);
    EXPECT_GT(furthest, 0.20f);
}

TEST_F(AnimatorTest, TravelsFasterWhenRunningThanWhenWalking) {
    m_animator->play(clip("idle"), true);
    run(1.0f);
    EXPECT_NEAR(m_animator->speed(), 0.0f, 0.01f);
    m_animator->play(clip("walk"), true);
    run(1.0f);
    const float walking = m_animator->speed();
    m_animator->play(clip("run"), true);
    run(1.0f);

    EXPECT_GT(walking, 0.6f);
    EXPECT_LT(walking, 2.0f);
    EXPECT_GT(m_animator->speed(), 1.8f * walking);
}

TEST_F(AnimatorTest, MovesSmoothlyFromClipToClip) {
    m_animator->play(clip("idle"), true);
    run(1.0f);
    Vec3 before = placeOf("wrist.L");
    m_animator->play(clip("wave"), false);
    float fastest = 0.0f;
    for (int frame = 0; frame < 60; ++frame) {
        m_animator->advance(FRAME);
        fastest = std::max(fastest, length(placeOf("wrist.L") - before));
        before = placeOf("wrist.L");
    }

    EXPECT_LT(fastest, 0.12f);
}

TEST_F(AnimatorTest, GoesBackToTheLoopAfterAClipThatPlaysOnce) {
    m_animator->play(clip("walk"), true);
    run(0.5f);
    m_animator->play(clip("wave"), false);
    EXPECT_EQ(m_animator->clip(), clip("wave"));

    run(m_library->duration(clip("wave")) + 1.0f);

    EXPECT_EQ(m_animator->clip(), clip("walk"));
}

TEST_F(AnimatorTest, BlinksNowAndThen) {
    m_animator->play(clip("idle"), true);
    float mostClosed = 0.0f;
    int openFrames = 0;
    for (int frame = 0; frame < 900; ++frame) {
        m_animator->advance(FRAME);
        mostClosed = std::max(mostClosed, m_animator->lidsClosed());
        openFrames += m_animator->lidsClosed() < 0.4f ? 1 : 0;
    }

    EXPECT_GT(mostClosed, 0.9f);
    EXPECT_GT(openFrames, 700);
}

TEST_F(AnimatorTest, HoldsStillWhenPaused) {
    m_animator->play(clip("run"), true);
    run(0.6f);
    m_animator->setPaused(true);
    run(1.0f);
    const Vec3 before = placeOf("foot.L");

    run(0.5f);

    EXPECT_LT(length(placeOf("foot.L") - before), 1.0e-3f);
}

TEST_F(AnimatorTest, OpensTheMouthWithTheJaw) {
    m_animator->play(clip("idle"), true);
    run(1.0f);
    const std::size_t jaw = Testing::bodySpace().findJoint("jaw").value();
    const Junk::Core::Quat closed = m_animator->locals()[jaw].rotation;
    EXPECT_NEAR(m_animator->mouthOpen(), 0.0f, 0.05f);

    m_animator->setExpression({.m_jawOpen = 1.0f});
    run(1.0f);

    const Junk::Core::Quat open = m_animator->locals()[jaw].rotation;
    EXPECT_GT(m_animator->mouthOpen(), 0.95f);
    EXPECT_LT(std::abs(closed.x * open.x + closed.y * open.y + closed.z * open.z + closed.w * open.w), 0.998f);
}

}  // namespace
}  // namespace MakersDozen::Creator
