#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Animation/AnimationLibrary.h"
#include "Junk/Animation/Animator.h"
#include "Junk/Assets/AssetBytes.h"
#include "Junk/Assets/Pack.h"
#include "Junk/Cook/Cooker.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Tools/Cli/Commands.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/ClipExport.h"
#include "MakersDozen/Tools/Motion/ClipLoop.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Cli {
namespace {

constexpr float TOLERANCE = 2e-3f;

/// How often the test plays a clip that loops.
constexpr std::size_t PASSES = 10;

/// Makes a clip with `md motion generate`, builds a character with it and with a hand-made loop, and cooks it.
class GeneratedClipTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::filesystem::remove_all(m_directory);
        std::filesystem::create_directories(m_directory);
        write(
            "walk.motion.json",
            R"({"formatVersion": 1, "name": "walk", "prompt": "a person walks forward", "seconds": 2.0,
                "path": [{"at": 0.0, "x": 0.0, "z": 0.0}, {"at": 2.0, "x": 0.5, "z": 2.0}]})");
        write(
            "walker.character.json",
            R"({"formatVersion": 1, "name": "walker", "clips": ["walk.clip.json", "loop.clip.json"]})");
        const std::filesystem::path model = std::filesystem::path(MD_TEST_MOTION_MODEL_DIR) / "tiny";
        Command generate;
        generate.m_kind = CommandKind::MOTION_GENERATE;
        generate.m_anny = MD_TEST_ANNY_MODEL;
        generate.m_model = model / "tiny-motion.gguf";
        generate.m_textModel = model / "tiny-text.gguf";
        generate.m_threads = 1;
        generate.m_specs = {m_directory / "walk.motion.json"};
        const CommandOutcome made = runCommand(generate);
        ASSERT_EQ(made.m_exitCode, 0) << made.m_errors.front();
        const auto clip = Motion::parseClipJson(Common::readFileText(m_directory / "walk.clip.json").value());
        ASSERT_TRUE(clip) << clip.error().m_message;
        m_clip = clip.value();
        m_loop = Motion::closeLoop(glance(), Motion::LoopCut{.m_first = 0, .m_last = 40});
        write("loop.clip.json", Motion::writeClipJson(m_loop));
        Command build;
        build.m_kind = CommandKind::BUILD;
        build.m_anny = MD_TEST_ANNY_MODEL;
        build.m_output = m_directory;
        build.m_specs = {m_directory / "walker.character.json"};
        const CommandOutcome built = runCommand(build);
        ASSERT_EQ(built.m_exitCode, 0) << built.m_errors.front();
        cook();
    }

    void TearDown() override {
        std::filesystem::remove_all(m_directory);
    }

    /// Starts to play the clip `name`, its root's way over the ground taken out as root motion. A clip that loops hands
    /// over its turns too, so that each pass goes on in the direction the last one ended in.
    void play(std::string_view name, bool loops) {
        ASSERT_NE(m_animator, nullptr);
        ASSERT_TRUE(m_animator->setRootMotion(
            {.m_rootNode = m_rootNode, .m_translationXZ = true, .m_translationY = false, .m_yaw = loops}));
        const std::optional<std::uint32_t> clip = m_animator->findClip(name);
        ASSERT_TRUE(clip.has_value());
        ASSERT_TRUE(m_animator->play(*clip, Junk::Animation::PlayOptions{.m_loop = loops}));
    }

    std::filesystem::path m_directory = std::filesystem::temp_directory_path() / "md-generated-clip-test";
    Motion::MotionClip m_clip;
    Motion::MotionClip m_loop;
    std::size_t m_nodes = 0;
    std::uint32_t m_rootNode = Junk::Assets::NO_INDEX;
    std::unique_ptr<Junk::Animation::Animator> m_animator;

private:
    void write(const std::string& name, const std::string& text) const {
        ASSERT_TRUE(Common::writeFileText(m_directory / name, text));
    }

    /// The body as the clip starts, moving 1 m along a slight curve in 41 frames while its head swings once to and fro
    /// and ends 0.5 rad away from where it began.
    [[nodiscard]] Motion::MotionClip glance() const {
        Motion::MotionClip clip = m_clip;
        clip.m_name = "loop";
        const std::size_t bones = clip.m_skeleton.m_names.size();
        const std::size_t head = static_cast<std::size_t>(
            std::ranges::find(clip.m_skeleton.m_names, "head") - clip.m_skeleton.m_names.begin());
        clip.m_rootPositions.resize(41);
        clip.m_rotations.resize(41 * bones);
        clip.m_contacts.assign(41, {false, false, false, false});
        for (std::size_t frame = 0; frame < 41; ++frame) {
            const double share = static_cast<double>(frame) / 40.0;
            const double swing = 0.3 * std::sin(2.0 * std::numbers::pi * share) + 0.5 * share;
            std::copy_n(
                m_clip.m_rotations.begin(),
                bones,
                clip.m_rotations.begin() + static_cast<std::ptrdiff_t>(frame * bones));
            clip.m_rotations[frame * bones] = Motion::axisAngle({0.0, 1.0, 0.0}, 0.2 * share) * m_clip.m_rotations[0];
            clip.m_rotations[frame * bones + head] =
                clip.m_rotations[frame * bones + head] * Motion::axisAngle({0.0, 1.0, 0.0}, swing);
            clip.m_rootPositions[frame] = {
                5.0 - 5.0 * std::cos(0.2 * share), m_clip.m_rootPositions[0].y, 5.0 * std::sin(0.2 * share)};
        }
        return clip;
    }

    void cook() {
        const auto glb = Common::readFileBytes(m_directory / "walker.glb");
        ASSERT_TRUE(glb) << glb.error().m_message;
        Junk::Cook::CookOptions options;
        options.m_textureMode = Junk::Cook::TextureMode::RGBA8;
        const auto noResource = [](const std::string&) -> std::optional<std::vector<std::byte>> {
            return std::nullopt;
        };
        const auto cooked = Junk::Cook::cookScene(
            Junk::Cook::CookInput{.m_asset = glb.value(), .m_readResource = noResource},
            options,
            Junk::Cook::CookResources{.m_jobs = 1});
        ASSERT_TRUE(cooked) << cooked.error().m_message;
        const Junk::Assets::PackReadResult pack =
            Junk::Assets::Pack::read(Junk::Assets::OwnedAssetBytes::create(cooked.value().m_pack));
        ASSERT_TRUE(pack) << Junk::Assets::describe(pack.error());
        for (std::size_t node = 0; node < pack.value().nodes().size(); ++node) {
            if (pack.value().name(pack.value().nodes()[node].m_name) == "root") {
                m_rootNode = static_cast<std::uint32_t>(node);
            }
        }
        Junk::Animation::AnimationLibrary library = Junk::Animation::readAnimationLibrary(pack.value());
        m_nodes = library.m_rig.m_parents.size();
        m_animator = Junk::Animation::Animator::create(
            std::make_shared<const std::vector<Junk::Animation::AnimationClip>>(std::move(library.m_clips)),
            static_cast<std::uint32_t>(m_nodes));
        ASSERT_NE(m_animator, nullptr);
    }
};

TEST_F(GeneratedClipTest, PlaysItsPathAsRootMotionAndItsFootsteps) {
    play("walk", false);
    std::size_t steps = 0;
    for (std::size_t frame = 1; frame < Motion::frameCount(m_clip); ++frame) {
        m_animator->update(static_cast<float>(m_clip.m_frameSeconds));
        for (const auto& event : m_animator->firedEvents()) {
            EXPECT_EQ(event.m_event->m_name, Motion::FOOTSTEP_EVENT);
            ++steps;
        }
    }
    const Common::Vec3d moved = m_clip.m_rootPositions.back() - m_clip.m_rootPositions.front();
    const Junk::Animation::RootMotionDelta delta = m_animator->consumeRootMotion();
    EXPECT_NEAR(delta.m_translation.x, static_cast<float>(moved.x), TOLERANCE);
    EXPECT_NEAR(delta.m_translation.z, static_cast<float>(moved.z), TOLERANCE);
    EXPECT_GT(delta.m_translation.z, 1.0f);

    std::size_t landings = 0;
    for (std::size_t frame = 1; frame < Motion::frameCount(m_clip); ++frame) {
        const auto& now = m_clip.m_contacts[frame];
        const auto& before = m_clip.m_contacts[frame - 1];
        for (const std::size_t heel : {0u, 2u}) {
            if ((now[heel] || now[heel + 1]) && !before[heel] && !before[heel + 1]) {
                ++landings;
            }
        }
    }
    EXPECT_EQ(steps, landings);
    EXPECT_GT(landings, 0u);
}

TEST_F(GeneratedClipTest, ALoopGoesOnPassAfterPassWithoutAJump) {
    play("loop", true);
    const std::size_t frames = Motion::frameCount(m_loop) - 1;
    float farthestStep = 0.0f;
    float largestTurn = 0.0f;
    float largestTurnAtSeam = 0.0f;
    Junk::Core::Vec3 place{};
    Junk::Core::Quat heading{};
    std::vector<Junk::Core::Transform> before(m_nodes);
    m_animator->sample(before);
    for (std::size_t frame = 0; frame < PASSES * frames; ++frame) {
        m_animator->update(static_cast<float>(m_loop.m_frameSeconds));
        const Junk::Animation::RootMotionDelta step = m_animator->consumeRootMotion();
        place = place + rotate(heading, step.m_translation);
        heading = heading * step.m_rotation;
        farthestStep = std::max(farthestStep, length(step.m_translation));

        std::vector<Junk::Core::Transform> pose(m_nodes);
        m_animator->sample(pose);
        float& largest = (frame + 1) % frames == 0 ? largestTurnAtSeam : largestTurn;
        for (std::size_t node = 0; node < m_nodes; ++node) {
            const float cosine = std::abs(dot(pose[node].rotation, before[node].rotation));
            largest = std::max(largest, 2.0f * std::acos(std::min(1.0f, cosine)));
        }
        before = pose;
    }

    Common::RigidTransform passes;
    double farthestOwnStep = 0.0;
    for (std::size_t pass = 0; pass < PASSES; ++pass) {
        passes = Common::compose(passes, Motion::toTransform(Motion::passOf(m_loop)));
    }
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const Common::Vec3d step = m_loop.m_rootPositions[frame + 1] - m_loop.m_rootPositions[frame];
        farthestOwnStep = std::max(farthestOwnStep, std::hypot(step.x, step.z));
    }
    const Common::Vec3d start = m_loop.m_rootPositions.front();
    const Common::Vec3d way = Common::transformPoint(passes, start) - start;
    EXPECT_GT(std::hypot(way.x, way.z), 5.0);
    EXPECT_NEAR(length(place), static_cast<float>(std::hypot(way.x, way.z)), 1e-2f);
    EXPECT_NEAR(farthestStep, static_cast<float>(farthestOwnStep), TOLERANCE);
    EXPECT_GT(largestTurn, 0.0f);
    EXPECT_LE(largestTurnAtSeam, largestTurn);
}

}  // namespace
}  // namespace MakersDozen::Tools::Cli
