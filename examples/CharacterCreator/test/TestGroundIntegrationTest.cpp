#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "CreatorPortInterface.h"
#include "ItemStage.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShader.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/RhiVulkan/VulkanContext.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterModel.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Riding/RiderFigure.h"
#include "MakersDozen/Roaming/RoamingMotion.h"
#include "MakersDozen/Vehicles/DriverPlace.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "TestGround.h"

namespace MakersDozen::CharacterCreator {
namespace {

namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;

using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;
constexpr int SECOND = 60;
constexpr float HALF_TURN = 3.14159265f;

std::vector<std::byte> readData(std::string_view name) {
    std::ifstream file(std::filesystem::path(MD_CREATOR_DATA) / name, std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    const std::span<const std::byte> view = std::as_bytes(std::span(bytes));
    return {view.begin(), view.end()};
}

/// Which way `view` looks along the ground, in radians to the left of +Z.
float headingOf(const Transform& view) {
    const Vec3 ahead = rotate(view.rotation, Vec3{0.0f, 0.0f, -1.0f});
    return std::atan2(ahead.x, ahead.z);
}

/// Gives files at once and keeps the last report of each word, and how many there were.
class DataPort final : public CreatorPortInterface {
public:
    void request(std::string_view) override {
    }
    [[nodiscard]] RequestedFile take(std::string_view name) override {
        std::vector<std::byte> bytes = readData(name);
        return bytes.empty() ? RequestedFile{.m_state = FileState::MISSING}
                             : RequestedFile{.m_state = FileState::READY, .m_bytes = std::move(bytes)};
    }
    [[nodiscard]] std::optional<std::string> nextCommand() override {
        return std::nullopt;
    }
    void report(std::string_view word, std::string_view about) override {
        m_last[std::string(word)] = about;
        ++m_counts[std::string(word)];
    }
    void deliver(std::string_view, std::span<const std::byte>) override {
    }

    std::map<std::string, std::string> m_last;
    std::map<std::string, int> m_counts;
};

/// Plays on the test ground as a player does, with a character of the usual build. It needs a device to be drawn with:
/// the tests are skipped without.
class TestGroundIntegrationTest : public testing::Test {
protected:
    static void SetUpTestSuite() {
        s_device = Junk::RhiVulkan::createVulkanDevice(
            {.m_validation = false,
             .m_onError = [](Rhi::DeviceError, std::string_view message) { ADD_FAILURE() << message; }});
    }

    static void TearDownTestSuite() {
        s_device.reset();
    }

    void SetUp() override {
        if (s_device == nullptr) {
            GTEST_SKIP() << "no Vulkan device";
        }
        m_shaders = Render::MaterialShaderLibrary::create(Creator::shaderSources());
        m_renderer = Render::ForwardRenderer::create(
            *s_device, {.m_colorFormat = Rhi::TextureFormat::RGBA8_UNORM, .m_sampleCount = 1});
        m_scene = Render::SceneGraph::create(1024);
        ASSERT_NE(m_space, nullptr);
        ASSERT_NE(m_renderer, nullptr);
        m_animator = Creator::Animator::create(*m_space, *m_motions);
        m_model = Creator::CharacterModel::create(
            *m_renderer, *m_shaders, *m_scene, *m_bodyFile, *m_space, Creator::modelQuality(Render::QualityTier::LOW));
        ASSERT_NE(m_model, nullptr);
        for (const std::string& name : m_model->missingFiles(RECIPE)) {
            ASSERT_TRUE(m_model->addFile(name, readData(name))) << name;
        }
        ASSERT_TRUE(m_model->show(RECIPE));
        m_animator->setBody(m_model->body(), m_model->soles(), m_model->wornClothes());
        m_items = std::make_unique<ItemStage>(
            m_port,
            ItemStage::Surroundings{*m_renderer, *m_shaders, *m_scene, Render::QualityTier::LOW},
            *m_space,
            *m_motions);
        const std::unique_ptr<Creator::ArrayFile> holds = Creator::ArrayFile::create(readData("holds.mdca"));
        m_figure = Riding::RiderFigure::create(*m_space, *m_motions, *holds);
        ASSERT_NE(m_figure, nullptr);
        const std::unique_ptr<Creator::ArrayFile> roaming = Creator::ArrayFile::create(readData("roaming.mdca"));
        m_ground = TestGround::create(
            {*m_renderer,
             *m_shaders,
             *m_scene,
             Render::QualityTier::LOW,
             *m_space,
             *m_motions,
             *m_animator,
             *m_model,
             *m_items,
             m_port,
             *m_figure},
            Roaming::RoamingMotion::create(*roaming, *m_space, *m_motions),
            m_model->body(),
            Roaming::bearingOf(RECIPE),
            CAR);
        ASSERT_NE(m_ground, nullptr);
    }

    void frame() {
        m_ground->advance({}, FRAME);
        m_model->setPlace(m_animator->place());
        m_items->prepare(*m_animator, *m_model);
        m_items->advance(*m_animator, *m_model, FRAME);
        m_model->pose(*m_animator, FRAME);
        m_ground->strike();
    }

    /// Goes on until `isOver`, or for `seconds` at most. Returns whether it is over.
    bool playUntil(const std::function<bool()>& isOver, float seconds) {
        for (int passed = 0; passed < static_cast<int>(seconds * SECOND); ++passed) {
            if (isOver()) {
                return true;
            }
            frame();
        }
        return isOver();
    }

    void tap(std::string_view control) {
        m_ground->press(control, true);
        frame();
        m_ground->press(control, false);
    }

    /// Where the character is, seen from where it starts.
    [[nodiscard]] Vec3 feet() const {
        return m_animator->place().m_position - m_ground->plan().m_start.m_place;
    }

    [[nodiscard]] float hipsHeight() const {
        return m_animator->place().m_position.y + m_animator->globals()[0].translation.y;
    }

    /// Steers towards `goal`, seen from where the character starts.
    void head(const Vec3& goal) {
        const Vec3 way = goal - feet();
        const float off = std::atan2(way.x, way.z) - headingOf(m_ground->view());
        m_ground->steer(-std::sin(off), std::cos(off));
    }

    /// Goes to within `near` of `goal`. Returns whether it got there.
    bool goTo(const Vec3& goal, float near) {
        const bool isThere = playUntil(
            [&] {
                head(goal);
                const Vec3 way = goal - feet();
                return std::hypot(way.x, way.z) < near;
            },
            20.0f);
        m_ground->steer(0.0f, 0.0f);
        return isThere;
    }

    [[nodiscard]] std::string said(const std::string& word) const {
        const auto found = m_port.m_last.find(word);
        return found == m_port.m_last.end() ? std::string() : found->second;
    }

    /// Lays out weapons until it is `weapon`, and picks it up.
    void pickUp(const std::string& weapon) {
        ASSERT_TRUE(playUntil([&] { return !said("weapon").empty(); }, 2.0f));
        for (int tries = 0; tries < 40 && !said("weapon").starts_with(weapon); ++tries) {
            m_port.m_last.clear();
            ASSERT_TRUE(m_ground->restart(CAR));
            ASSERT_TRUE(playUntil([&] { return !said("weapon").empty(); }, 2.0f));
        }
        ASSERT_TRUE(playUntil(
            [&] {
                head({-2.3f, 0.0f, 2.4f});
                return said("weapon") == weapon + " near";
            },
            8.0f));
        m_ground->steer(0.0f, 0.0f);
        tap("use");
        ASSERT_TRUE(playUntil([&] { return said("weapon") == weapon + " held"; }, 8.0f));
        ASSERT_TRUE(playUntil([&] { return !m_items->isMoving(); }, 3.0f));
    }

    [[nodiscard]] Vec3 placeOf(std::string_view item, std::string_view mark = {}) const {
        return m_items->items()->whereIs(item, mark).value_or(Transform{}).translation;
    }

    [[nodiscard]] Vec3 wrist(std::string_view side) const {
        const std::size_t joint = m_space->findJoint("wrist" + std::string(side)).value();
        return m_animator->place().m_position +
               rotate(
                   Junk::Core::Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, m_animator->place().m_heading),
                   m_animator->globals()[joint].translation);
    }

    static const Creator::CharacterRecipe RECIPE;
    static const Vehicles::VehicleRecipe CAR;
    static std::unique_ptr<Rhi::RenderDeviceInterface> s_device;

    DataPort m_port;
    const std::unique_ptr<Creator::ArrayFile> m_bodyFile = Creator::ArrayFile::create(readData("body.mdca"));
    const std::unique_ptr<Creator::ArrayFile> m_motionFile = Creator::ArrayFile::create(readData("motion.mdca"));
    const std::unique_ptr<Creator::BodySpace> m_space = Creator::BodySpace::create(*m_bodyFile);
    const std::unique_ptr<Creator::MotionLibrary> m_motions = Creator::MotionLibrary::create(*m_motionFile, *m_space);
    std::unique_ptr<Render::MaterialShaderLibrary> m_shaders;
    std::unique_ptr<Render::ForwardRenderer> m_renderer;
    std::unique_ptr<Render::SceneGraph> m_scene;
    std::unique_ptr<Creator::Animator> m_animator;
    std::unique_ptr<Creator::CharacterModel> m_model;
    std::unique_ptr<ItemStage> m_items;
    std::unique_ptr<Riding::RiderFigure> m_figure;
    std::unique_ptr<TestGround> m_ground;
};

const Creator::CharacterRecipe TestGroundIntegrationTest::RECIPE{};
const Vehicles::VehicleRecipe TestGroundIntegrationTest::CAR{.m_body = Vehicles::BodyStyle::SALOON};
std::unique_ptr<Rhi::RenderDeviceInterface> TestGroundIntegrationTest::s_device;

class WeaponIntegrationTest : public TestGroundIntegrationTest, public testing::WithParamInterface<const char*> {};

TEST_P(WeaponIntegrationTest, PicksTheWeaponUpWithoutAJump) {
    const std::string weapon = GetParam();
    ASSERT_NO_FATAL_FAILURE(pickUp(weapon));
    EXPECT_LT(length(placeOf(weapon) - wrist(".R")), 0.35f);

    m_port.m_last.clear();
    ASSERT_TRUE(m_ground->restart(CAR));
    ASSERT_TRUE(playUntil([&] { return !said("weapon").empty(); }, 2.0f));
    EXPECT_FALSE(said("weapon").starts_with(weapon));
}

TEST_P(WeaponIntegrationTest, WalksOnBothLegsWithIt) {
    ASSERT_NO_FATAL_FAILURE(pickUp(GetParam()));
    const std::size_t foot = m_space->findJoint("foot.L").value();
    m_ground->steer(0.6f, -1.0f);
    float ahead = 0.0f;
    float behind = 0.0f;
    for (int passed = 0; passed < 3 * SECOND; ++passed) {
        frame();
        const float along = m_animator->globals()[foot].translation.z;
        ahead = std::max(ahead, along);
        behind = std::min(behind, along);
    }
    EXPECT_GT(ahead - behind, 0.4f);
}

TEST_P(WeaponIntegrationTest, HitsATargetWithIt) {
    const std::string weapon = GetParam();
    ASSERT_NO_FATAL_FAILURE(pickUp(weapon));
    ASSERT_TRUE(goTo({-3.9f, 0.0f, 5.5f}, 0.5f));
    ASSERT_TRUE(goTo({-3.4f, 0.0f, weapon == "sword" ? 10.6f : 7.0f}, 0.25f));
    m_ground->press("strike", true);
    EXPECT_TRUE(playUntil([&] { return m_port.m_counts["struck"] > 0; }, 5.0f));
    m_ground->press("strike", false);
}

INSTANTIATE_TEST_SUITE_P(
    Weapons,
    WeaponIntegrationTest,
    testing::Values("sword", "pistol", "rifle"),
    [](const testing::TestParamInfo<const char*>& tried) { return std::string(tried.param); });

TEST_F(TestGroundIntegrationTest, SitsDownOnABenchAndGetsUp) {
    const Driving::Obstacle bench = *std::ranges::find_if(m_ground->plan().m_obstacles, [](const auto& obstacle) {
        return obstacle.m_kind == Driving::ObstacleKind::BENCH;
    });
    const Vec3 seat = bench.m_position - m_ground->plan().m_start.m_place;
    ASSERT_TRUE(playUntil(
        [&] {
            head(seat);
            return said("seat") == "near";
        },
        20.0f));
    m_ground->steer(0.0f, 0.0f);
    tap("use");

    ASSERT_TRUE(playUntil([&] { return said("seat") == "taken"; }, 10.0f));
    std::ignore = playUntil([] { return false; }, 3.0f);
    const float sitting = hipsHeight();
    EXPECT_LT(length(feet() - seat), 0.5f * Driving::BENCH_WIDTH);
    EXPECT_LT(sitting, Driving::BENCH_HEIGHT + 0.25f);

    tap("use");
    ASSERT_TRUE(playUntil([&] { return said("seat") == "near"; }, 6.0f));
    std::ignore = playUntil([] { return false; }, 1.0f);
    EXPECT_GT(hipsHeight(), sitting + 0.25f);
    EXPECT_NEAR(feet().y, 0.0f, 0.02f);
}

TEST_F(TestGroundIntegrationTest, TellsWhatIsPlayedWhileGuidesAreShown) {
    std::ignore = playUntil([] { return false; }, 0.5f);
    EXPECT_EQ(said("playing"), "");
    m_ground->setGuides(true);
    m_ground->steer(0.0f, 1.0f);
    std::ignore = playUntil([] { return false; }, 1.0f);
    const std::string walk = said("playing");
    EXPECT_FALSE(walk.empty());
    for (std::size_t side = 0; side < 2; ++side) {
        EXPECT_TRUE(playUntil([&] { return m_animator->contacts().m_feet[side].has_value(); }, 1.5f)) << side;
        EXPECT_TRUE(playUntil([&] { return !m_animator->contacts().m_feet[side].has_value(); }, 1.5f)) << side;
    }
    tap("fall");
    EXPECT_EQ(said("playing"), "Physics");
    m_ground->setGuides(false);
    EXPECT_EQ(said("playing"), "");
}

TEST_F(TestGroundIntegrationTest, FallsOverAndGetsUpAgain) {
    std::ignore = playUntil([] { return false; }, 0.5f);
    const float standing = hipsHeight();
    for (int side = 0; side < 4; ++side) {
        tap("fall");
        EXPECT_EQ(said("fall"), "down");
        ASSERT_TRUE(playUntil([&] { return hipsHeight() < 0.4f; }, 3.0f)) << side;
        ASSERT_TRUE(playUntil([&] { return said("fall") == "up"; }, 12.0f)) << side;
        std::ignore = playUntil([] { return false; }, 5.0f);
        EXPECT_NEAR(hipsHeight(), standing, 0.06f) << side;
        EXPECT_NEAR(feet().y, 0.0f, 0.02f) << side;
    }
}

TEST_F(TestGroundIntegrationTest, WhoeverGoesIntoTheWaterIsBackAtTheStart) {
    ASSERT_TRUE(m_ground->restart(Vehicles::VehicleRecipe{.m_body = Vehicles::BodyStyle::KAYAK}));
    m_ground->press("run", true);
    m_ground->steer(0.0f, 1.0f);
    float farthest = 0.0f;
    float lowest = 0.0f;
    EXPECT_TRUE(playUntil(
        [&] {
            const float away = length(feet());
            farthest = std::max(farthest, away);
            lowest = std::min(lowest, feet().y);
            return away < farthest - 1.0f;
        },
        20.0f));
    EXPECT_LT(length(feet()), 0.2f);
    EXPECT_LT(lowest, -0.5f);
}

TEST_F(TestGroundIntegrationTest, FallsAheadOutOfARun) {
    m_ground->press("run", true);
    m_ground->steer(0.0f, 1.0f);
    std::ignore = playUntil([] { return false; }, 1.0f);
    const Vec3 ran = feet();
    tap("fall");
    m_ground->steer(0.0f, 0.0f);
    m_ground->press("run", false);
    ASSERT_TRUE(playUntil([&] { return said("fall") == "up"; }, 12.0f));
    EXPECT_GT(length(feet() - ran), 0.5f);
}

TEST_F(TestGroundIntegrationTest, PutsTheWeaponAsideToFall) {
    pickUp("sword");
    tap("fall");
    std::ignore = playUntil([] { return false; }, 1.0f);
    const Vec3 hand = wrist(".R");
    EXPECT_GT(length(placeOf("sword") - hand), 0.25f);
    ASSERT_TRUE(playUntil([&] { return said("fall") == "up"; }, 12.0f));
    std::ignore = playUntil([] { return false; }, 1.5f);
    EXPECT_LT(length(placeOf("sword") - wrist(".R")), 0.25f);
}

TEST_F(TestGroundIntegrationTest, StandsAtTheStartWhenRestartedWhileItLies) {
    tap("fall");
    std::ignore = playUntil([] { return false; }, 1.0f);
    ASSERT_TRUE(m_ground->restart(CAR));
    std::ignore = playUntil([] { return false; }, 0.5f);
    EXPECT_EQ(said("fall"), "up");
    EXPECT_LT(length(feet()), 0.2f);
    EXPECT_GT(hipsHeight(), 0.8f);
}

TEST_F(TestGroundIntegrationTest, LooksWhereItIsSteered) {
    std::ignore = playUntil([] { return false; }, 1.0f);
    m_ground->steer(1.0f, 0.0f);
    std::ignore = playUntil([] { return false; }, 0.1f);

    EXPECT_GT(std::abs(m_ground->pointOfInterest().x), 1.0f);
}

TEST_F(TestGroundIntegrationTest, LooksAtTheWeaponThatIsNear) {
    ASSERT_TRUE(playUntil(
        [&] {
            head({-2.3f, 0.0f, 2.4f});
            return said("weapon").ends_with(" near");
        },
        8.0f));
    m_ground->steer(0.0f, 0.0f);
    std::ignore = playUntil([] { return false; }, 0.5f);

    EXPECT_LT(length(m_ground->pointOfInterest()), 3.0f);
}

TEST_F(TestGroundIntegrationTest, PutsTheWeaponAsideToClimb) {
    ASSERT_NO_FATAL_FAILURE(pickUp("pistol"));
    ASSERT_TRUE(goTo({-4.4f, 0.0f, 5.0f}, 0.5f));
    ASSERT_TRUE(goTo({-4.4f, 0.0f, 14.9f}, 0.4f));
    const auto isInHolster = [&] { return length(placeOf("pistol") - placeOf("holster")) < 0.25f; };
    EXPECT_FALSE(isInHolster());
    ASSERT_TRUE(playUntil(
        [&] {
            head({-7.0f, 0.0f, 14.9f});
            m_ground->press("jump", feet().x < -4.6f);
            return feet().y > 0.25f && isInHolster();
        },
        8.0f));
    m_ground->press("jump", false);
    m_ground->steer(0.0f, 0.0f);
    EXPECT_TRUE(playUntil([&] { return !isInHolster(); }, 4.0f));
}

class RideIntegrationTest : public TestGroundIntegrationTest, public testing::WithParamInterface<Vehicles::BodyStyle> {
protected:
    void SetUp() override {
        TestGroundIntegrationTest::SetUp();
        if (!IsSkipped()) {
            m_port.m_last.clear();
            ASSERT_TRUE(m_ground->restart(Vehicles::VehicleRecipe{.m_body = GetParam()}));
        }
    }

    /// What the player can do with the vehicle now.
    [[nodiscard]] std::string word() const {
        const std::string all = said("vehicle");
        return all.substr(all.rfind(' ') + 1);
    }

    /// Walks up to the vehicle and gets in.
    void getIn() {
        const GroundPlan& plan = m_ground->plan();
        const Vehicles::DriverPlace seat = Vehicles::driverPlaceOf({.m_body = GetParam()});
        const Vec3 beside = plan.m_vehicle.translation + Vec3{seat.m_side * seat.m_edge, 0.0f, seat.m_hips.z};
        const Vec3 goal = (plan.m_isOutOfReach ? plan.m_landing.m_place : beside) - plan.m_start.m_place;
        m_ground->press("run", true);
        ASSERT_TRUE(playUntil(
            [&] {
                head(goal);
                return word() == "near";
            },
            20.0f));
        m_ground->press("run", false);
        m_ground->steer(0.0f, 0.0f);
        tap("use");
        ASSERT_TRUE(playUntil([&] { return word() == "stopped"; }, 16.0f)) << said("vehicle");
    }

    void getOut() {
        m_ground->press("brake", true);
        ASSERT_TRUE(playUntil([&] { return word() == "stopped" || word() == "adrift" || word() == "down"; }, 30.0f))
            << said("vehicle");
        m_ground->press("brake", false);
        tap("use");
        ASSERT_TRUE(playUntil([&] { return word() == "near"; }, 10.0f)) << said("vehicle");
    }
};

TEST_P(RideIntegrationTest, DrivesOffAndGetsOut) {
    ASSERT_NO_FATAL_FAILURE(getIn());
    const Vec3 start = feet();
    m_ground->press("faster", true);
    m_ground->steer(0.0f, Vehicles::isHelicopter(GetParam()) ? 1.0f : 0.0f);
    EXPECT_TRUE(playUntil([&] { return length(feet() - start) > 3.0f; }, 20.0f));
    m_ground->press("faster", false);
    m_ground->steer(0.0f, 0.0f);
    m_ground->press("slower", Vehicles::isAircraft(GetParam()));
    ASSERT_NO_FATAL_FAILURE(getOut());
    m_ground->press("slower", false);
    std::ignore = playUntil([] { return false; }, 2.0f);
    EXPECT_NEAR(feet().y, 0.0f, 0.02f);
}

INSTANTIATE_TEST_SUITE_P(
    Vehicles,
    RideIntegrationTest,
    testing::ValuesIn([] {
        std::vector<Vehicles::BodyStyle> styles;
        for (std::uint32_t style = 0; style < static_cast<std::uint32_t>(Vehicles::BodyStyle::COUNT); ++style) {
            styles.push_back(static_cast<Vehicles::BodyStyle>(style));
        }
        return styles;
    }()),
    [](const testing::TestParamInfo<Vehicles::BodyStyle>& tried) {
        return "Style" + std::to_string(static_cast<std::uint32_t>(tried.param));
    });

}  // namespace
}  // namespace MakersDozen::CharacterCreator
