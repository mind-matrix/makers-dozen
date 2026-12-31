#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "CreatorTestData.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/Carrier.h"
#include "MakersDozen/Creator/Item.h"
#include "MakersDozen/Creator/Motion.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;
/// How long the pose that follows a move is watched, in seconds.
constexpr float AFTER_A_MOVE = 0.6f;
/// The most by which the way a wrist goes in a frame differs from its way in the frame before, in metres.
constexpr float MOST_CHANGE_OF_A_STEP = 0.025f;

class CarrierTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_NE(m_carrier, nullptr);
        ASSERT_NE(m_animator, nullptr);
        for (const std::shared_ptr<const Item>& item : {m_sword, m_scabbard, m_crate}) {
            ASSERT_NE(item, nullptr);
        }
        wear({});
        m_animator->play(m_library->findClip("idle").value(), true);
        run(0.5f);
    }

    [[nodiscard]] static std::shared_ptr<const Item> shipped(const std::string& name) {
        return Item::create(ArrayFile::create(Testing::readData("items/" + name + ".mdca")));
    }

    /// The motions the application ships, with those for its items.
    [[nodiscard]] static std::unique_ptr<MotionLibrary> moves() {
        std::unique_ptr<MotionLibrary> library = MotionLibrary::create(Testing::motionFile(), Testing::bodySpace());
        const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("items/moves.mdca"));
        return library != nullptr && file != nullptr && library->add(*file) ? std::move(library) : nullptr;
    }

    void wear(const CharacterRecipe& recipe) {
        m_body = Testing::bodySpace().shape(recipe);
        const auto ankle = [&](const char* joint) {
            return m_body.m_joints[Testing::bodySpace().findJoint(joint).value()];
        };
        m_animator->setBody(m_body, solesOf(m_body.m_surface.m_positions, {ankle("foot.L"), ankle("foot.R")}), {});
        m_carrier->setBody(m_body, {}, m_animator->fingerEnds());
    }

    void step() {
        m_animator->setHands(m_carrier->advance(FRAME, m_standing), m_carrier->palms());
        m_animator->advance(FRAME);
        m_carrier->follow(*m_animator);
        for (const Junk::Animation::FiredEvent& fired : m_animator->player().firedEvents()) {
            m_carrier->act(fired.m_event->m_name, fired.m_event->m_payload);
        }
    }

    void run(float seconds) {
        for (float passed = 0.0f; passed < seconds; passed += FRAME) {
            step();
        }
    }

    /// Where `place` of an item at `item` is.
    [[nodiscard]] static Vec3 on(const Transform& item, const Transform& place) {
        return transformPoint(item, place.translation);
    }

    [[nodiscard]] Transform pointNow(AttachPoint point) const {
        return m_carrier->points().at(point, m_animator->globals());
    }

    [[nodiscard]] Vec3 placeOf(const char* joint) const {
        return m_animator->globals()[Testing::bodySpace().findJoint(joint).value()].translation;
    }

    /// How far the palm of `hand` is from its grip on `item`.
    [[nodiscard]] float missedBy(Hand hand, Carrier::ItemId id, const Item& item) const {
        const AttachPoint palm = hand == Hand::LEFT ? AttachPoint::LEFT_PALM : AttachPoint::RIGHT_PALM;
        return length(pointNow(palm).translation - on(m_carrier->at(id), item.holds()->grip(hand)->m_place));
    }

    const std::unique_ptr<ArrayFile> m_holds = ArrayFile::create(Testing::readData("holds.mdca"));
    const std::unique_ptr<MotionLibrary> m_library = moves();
    const std::unique_ptr<Animator> m_animator = Animator::create(Testing::bodySpace(), *m_library);
    const std::unique_ptr<Carrier> m_carrier = Carrier::create(*m_holds, Testing::bodySpace());
    const std::shared_ptr<const Item> m_sword = shipped("sword");
    const std::shared_ptr<const Item> m_scabbard = shipped("scabbard");
    const std::shared_ptr<const Item> m_crate = shipped("crate");
    BodyShape m_body;
    Transform m_standing{};
};

TEST_F(CarrierTest, LaysAnItemWhereItIsWorn) {
    const Carrier::ItemId id = m_carrier->add(m_sword->holds(), ItemPlace::wornAt(AttachPoint::LEFT_HIP));
    m_animator->play(m_library->findClip("walk").value(), true);
    run(1.0f);

    const Vec3 hip = pointNow(AttachPoint::LEFT_HIP).translation;
    EXPECT_NEAR(length(on(m_carrier->at(id), m_sword->holds()->restingOn(AttachPoint::LEFT_HIP)) - hip), 0.0f, 1.0e-4f);
    EXPECT_EQ(m_carrier->placeOf(id).m_kind, ItemPlace::Kind::POINT);
}

TEST_F(CarrierTest, TakesAnItemAgainFromWhereItWasLeftOnEveryBody) {
    CharacterRecipe small;
    small.m_heightCentimetres = 150.0f;
    CharacterRecipe tall;
    tall.m_heightCentimetres = 200.0f;
    tall.m_muscle = 0.9f;
    const Carrier::ItemId id = m_carrier->add(m_sword->holds(), ItemPlace::heldIn(Hand::RIGHT));
    for (const CharacterRecipe& recipe : {CharacterRecipe{}, small, tall}) {
        wear(recipe);
        m_carrier->move(id, ItemPlace::heldIn(Hand::RIGHT));
        m_animator->playOver(m_library->findClip("swordHold").value(), true);
        run(1.0f);
        const Transform left = m_carrier->at(id);
        m_carrier->move(id, ItemPlace::standing(left));
        m_animator->stopOver();
        run(1.0f);
        EXPECT_GT(missedBy(Hand::RIGHT, id, *m_sword), 0.1f) << recipe.m_heightCentimetres;

        ASSERT_TRUE(m_carrier->reach(Hand::RIGHT, id));
        run(1.0f);

        EXPECT_LT(missedBy(Hand::RIGHT, id, *m_sword), 0.01f) << recipe.m_heightCentimetres;
        EXPECT_NEAR(length(m_carrier->at(id).translation - left.translation), 0.0f, 1.0e-4f);
    }
}

TEST_F(CarrierTest, KeepsAnItemInTheHandThatTookIt) {
    const Carrier::ItemId id = m_carrier->add(m_sword->holds(), ItemPlace::wornAt(AttachPoint::LEFT_HIP));
    m_carrier->move(id, ItemPlace::heldIn(Hand::RIGHT));
    run(1.0f);
    m_animator->play(m_library->findClip("run").value(), true);

    float missed = 0.0f;
    for (int frame = 0; frame < 90; ++frame) {
        step();
        missed = std::max(missed, missedBy(Hand::RIGHT, id, *m_sword));
    }
    EXPECT_LT(missed, 0.002f);
    EXPECT_TRUE(m_carrier->isBusy(Hand::RIGHT));
    EXPECT_FALSE(m_carrier->isBusy(Hand::LEFT));
}

TEST_F(CarrierTest, HandsAnItemOverWithoutAJump) {
    const Carrier::ItemId id = m_carrier->add(m_sword->holds(), ItemPlace::wornAt(AttachPoint::LEFT_HIP));
    m_carrier->reach(Hand::RIGHT, id, 0.4f);
    run(0.6f);
    const Vec3 before = m_carrier->at(id).translation;

    m_carrier->act("take", "right 0.5");
    step();
    EXPECT_LT(length(m_carrier->at(id).translation - before), 0.01f);

    float fastest = 0.0f;
    Vec3 last = m_carrier->at(id).translation;
    for (int frame = 0; frame < 60; ++frame) {
        step();
        fastest = std::max(fastest, length(m_carrier->at(id).translation - last));
        last = m_carrier->at(id).translation;
    }
    EXPECT_LT(fastest, 0.05f);
    EXPECT_EQ(m_carrier->placeOf(id).m_kind, ItemPlace::Kind::RIGHT_HAND);
}

TEST_F(CarrierTest, KeepsAnItemWhereItIsWhenItsHoldsChange) {
    const Carrier::ItemId held = m_carrier->add(m_sword->holds(), ItemPlace::heldIn(Hand::RIGHT), "sword");
    const Carrier::ItemId worn = m_carrier->add(m_scabbard->holds(), ItemPlace::wornAt(AttachPoint::LEFT_HIP));
    run(0.5f);

    m_carrier->refit(held, std::make_shared<const ItemHolds>(m_sword->holds()->scaled(1.1f)));
    m_carrier->refit(worn, std::make_shared<const ItemHolds>(m_scabbard->holds()->scaled(1.1f)));
    run(0.5f);

    EXPECT_EQ(m_carrier->placeOf(held).m_kind, ItemPlace::Kind::RIGHT_HAND);
    EXPECT_EQ(m_carrier->placeOf(worn).m_kind, ItemPlace::Kind::POINT);
    const Transform grip = m_sword->holds()->scaled(1.1f).grip(Hand::RIGHT)->m_place;
    EXPECT_LT(length(pointNow(AttachPoint::RIGHT_PALM).translation - on(m_carrier->at(held), grip)), 0.002f);
}

TEST_F(CarrierTest, HoldsAnItemOutsideOfTheBody) {
    const Carrier::ItemId id = m_carrier->add(m_sword->holds(), ItemPlace::heldIn(Hand::RIGHT));
    m_animator->playOver(m_library->findClip("swordHold").value(), true);
    run(1.0f);
    const Transform before = m_carrier->at(id);
    const Vec3 inTheBody = placeOf("spine03") + Vec3{-0.03f, 0.0f, 0.05f};
    const Vec3 end = rotate(conjugate(before.rotation), inTheBody - before.translation);
    ASSERT_GT(length(m_animator->wayOut(std::array{inTheBody})), 0.05f);

    m_carrier->setOutline(id, std::array{end});
    run(1.0f);

    const Vec3 now = transformPoint(m_carrier->at(id), end);
    EXPECT_LT(length(m_animator->wayOut(std::array{now})), 0.01f);
    EXPECT_LT(missedBy(Hand::RIGHT, id, *m_sword), 0.01f);
}

TEST_F(CarrierTest, SetsAnItemDownAtASpotInTheWorld) {
    m_standing = {.translation = {2.0f, 0.0f, -1.0f}, .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 1.0f)};
    const Transform spot{.translation = {2.4f, 0.3f, -0.6f}};
    const Carrier::ItemId id = m_carrier->add(m_sword->holds(), ItemPlace::heldIn(Hand::RIGHT), "sword");
    run(0.5f);
    m_carrier->setSpot(spot);

    EXPECT_TRUE(m_carrier->act("put", "spot sword 0.2"));
    EXPECT_TRUE(m_carrier->act("release", "right 0.2"));
    run(0.5f);

    EXPECT_NEAR(length(transformPoint(m_standing, m_carrier->at(id).translation) - spot.translation), 0.0f, 1.0e-4f);
    EXPECT_FALSE(m_carrier->isBusy(Hand::RIGHT));
}

TEST_F(CarrierTest, TellsWhereAPlaceOfAnItemIsInTheWorld) {
    m_standing = {.translation = {2.0f, 0.0f, -1.0f}};
    const Transform spot{
        .translation = {2.4f, 0.3f, -0.6f},
        .rotation = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, std::numbers::pi_v<float> / 2.0f)};
    const Carrier::ItemId id = m_carrier->add(m_sword->holds(), ItemPlace::standing(spot), "sword");
    run(0.1f);

    const float blade = m_sword->holds()->mark("point")->translation.y;
    ASSERT_TRUE(m_carrier->inWorld(id, "point").has_value());
    EXPECT_LT(length(m_carrier->inWorld(id, "point")->translation - Vec3{2.4f - blade, 0.3f, -0.6f}), 1.0e-4f);
    EXPECT_LT(length(m_carrier->inWorld(id)->translation - spot.translation), 1.0e-4f);
    EXPECT_FALSE(m_carrier->inWorld(id, "muzzle").has_value());
    EXPECT_FALSE(m_carrier->inWorld(id + 1).has_value());
}

TEST_F(CarrierTest, CarriesACrateBetweenBothHands) {
    const Carrier::ItemId id = m_carrier->add(m_crate->holds(), ItemPlace::heldInBothHands());
    m_animator->playOver(m_library->findClip("crateCarry").value(), true);
    run(1.0f);
    EXPECT_LT(missedBy(Hand::LEFT, id, *m_crate), 0.01f);
    EXPECT_LT(missedBy(Hand::RIGHT, id, *m_crate), 0.01f);
}

TEST_F(CarrierTest, LetsTheHandGoBackToTheClip) {
    const Carrier::ItemId id = m_carrier->add(m_sword->holds(), ItemPlace::wornAt(AttachPoint::LEFT_HIP));
    m_carrier->reach(Hand::RIGHT, id);
    run(0.6f);
    m_carrier->release(Hand::RIGHT);
    run(0.6f);

    const std::size_t wrist = Testing::bodySpace().findJoint("wrist.R").value();
    const Vec3 inClip = m_animator->wristsInClips()[1].translation;
    EXPECT_NEAR(length(m_animator->globals()[wrist].translation - inClip), 0.0f, 1.0e-3f);
}

TEST_F(CarrierTest, MovesTheHandsSmoothlyThroughEveryMove) {
    m_carrier->add(m_scabbard->holds(), ItemPlace::wornAt(AttachPoint::LEFT_HIP), "scabbard");
    m_carrier->add(m_sword->holds(), ItemPlace::wornAt(AttachPoint::LEFT_HIP), "sword");
    m_carrier->add(shipped("rifle")->holds(), ItemPlace::wornAt(AttachPoint::BACK), "rifle");
    m_carrier->add(shipped("pistol")->holds(), ItemPlace::wornAt(AttachPoint::RIGHT_HIP), "pistol");
    const float floorY = std::ranges::min(m_body.m_surface.m_positions, {}, &Vec3::y).y;
    const Transform floor{.translation = {0.0f, floorY, 0.45f}};
    m_carrier->add(m_crate->holds(), ItemPlace::standing(floor), "crate");
    m_carrier->setSpot(floor);
    const std::array<std::pair<const char*, const char*>, 15> moves{{
        {"swordDraw", "swordHold"},
        {"swordSwing", "swordHold"},
        {"swordSheathe", nullptr},
        {"pistolDraw", "pistolCarry"},
        {"pistolRaise", "pistolAim"},
        {"pistolFire", "pistolAim"},
        {"pistolLower", "pistolCarry"},
        {"pistolHolster", nullptr},
        {"rifleTake", "rifleCarry"},
        {"rifleRaise", "rifleAim"},
        {"rifleFire", "rifleAim"},
        {"rifleLower", "rifleCarry"},
        {"rifleSling", nullptr},
        {"crateLift", "crateCarry"},
        {"crateDown", nullptr},
    }};
    for (const auto& [move, next] : moves) {
        const std::size_t clip = m_library->findClip(move).value();
        m_animator->playOver(clip, false, next == nullptr ? std::nullopt : m_library->findClip(next));
        std::array<Vec3, 2> last{placeOf("wrist.L"), placeOf("wrist.R")};
        std::array<Vec3, 2> way{};
        const int frames = static_cast<int>((m_library->duration(clip) + AFTER_A_MOVE) / FRAME);
        for (int frame = 0; frame < frames; ++frame) {
            step();
            const std::array<Vec3, 2> now{placeOf("wrist.L"), placeOf("wrist.R")};
            for (std::size_t side = 0; side < now.size(); ++side) {
                const Vec3 went = now[side] - last[side];
                if (frame > 0) {
                    EXPECT_LT(length(went - way[side]), MOST_CHANGE_OF_A_STEP)
                        << move << ", hand " << side << ", " << static_cast<float>(frame) * FRAME << " s";
                }
                way[side] = went;
            }
            last = now;
        }
    }
}

TEST_F(CarrierTest, PointsAWeaponAtWhatIsAimedAt) {
    CharacterRecipe small;
    small.m_heightCentimetres = 150.0f;
    CharacterRecipe tall;
    tall.m_heightCentimetres = 200.0f;
    tall.m_muscle = 0.9f;
    m_animator->play(m_library->findClip("walk").value(), true);
    for (const auto& [name, place] :
         {std::pair{"pistol", ItemPlace::heldIn(Hand::RIGHT)},
          std::pair{"rifle", ItemPlace::wornAt(AttachPoint::RIGHT_SHOULDER)}}) {
        const Carrier::ItemId id = m_carrier->add(shipped(name)->holds(), place, name);
        m_carrier->reach(Hand::LEFT, id);
        m_carrier->reach(Hand::RIGHT, id);
        m_animator->playOver(m_library->findClip(std::string(name) + "Aim").value(), true);
        for (const CharacterRecipe& recipe : {CharacterRecipe{}, small, tall}) {
            wear(recipe);
            for (const Vec3& goal : {Vec3{0.0f, 0.6f, 9.0f}, Vec3{3.0f, 0.0f, 6.0f}, Vec3{-2.5f, 2.0f, 7.0f}}) {
                m_animator->setAim({.m_from = m_carrier->belongs(id, "muzzle").value(), .m_at = goal, .m_share = 1.0f});
                run(0.6f);

                const Transform muzzle = m_carrier->inWorld(id, "muzzle").value();
                const Vec3 way = normalize(goal - muzzle.translation);
                EXPECT_GT(dot(rotate(muzzle.rotation, {0.0f, 0.0f, 1.0f}), way), std::cos(0.02f))
                    << name << " at " << goal.x << ", " << goal.y;
            }
        }
        m_animator->setAim({});
        m_carrier->remove(id);
    }
}

TEST_F(CarrierTest, FreesTheHandsOfAnItemThatIsGone) {
    const Carrier::ItemId id = m_carrier->add(m_sword->holds(), ItemPlace::heldIn(Hand::RIGHT));
    run(0.3f);
    m_carrier->remove(id);
    run(0.6f);
    EXPECT_FALSE(m_carrier->isBusy(Hand::RIGHT));
}

TEST_F(CarrierTest, ReachesOnlyForWhatTheHandCanHold) {
    const Carrier::ItemId id = m_carrier->add(m_scabbard->holds(), ItemPlace::wornAt(AttachPoint::LEFT_HIP));
    EXPECT_TRUE(m_carrier->reach(Hand::LEFT, id));
    EXPECT_FALSE(m_carrier->reach(Hand::RIGHT, id));
    EXPECT_FALSE(m_carrier->isBusy(Hand::RIGHT));
}

TEST_F(CarrierTest, MeansTheItemThatAnEventNames) {
    m_carrier->add(m_scabbard->holds(), ItemPlace::wornAt(AttachPoint::LEFT_HIP), "scabbard");
    const Carrier::ItemId sword = m_carrier->add(m_sword->holds(), ItemPlace::wornAt(AttachPoint::LEFT_HIP), "sword");

    EXPECT_TRUE(m_carrier->act("put", "back sword"));
    EXPECT_EQ(m_carrier->placeOf(sword).m_point, AttachPoint::BACK);
    EXPECT_TRUE(m_carrier->act("take", "right bow"));
    EXPECT_FALSE(m_carrier->isBusy(Hand::RIGHT));
    EXPECT_FALSE(m_carrier->act("footstep", "left"));
}

}  // namespace
}  // namespace MakersDozen::Creator
