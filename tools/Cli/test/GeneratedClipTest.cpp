#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Junk/Animation/AnimationLibrary.h"
#include "Junk/Animation/Animator.h"
#include "Junk/Assets/AssetBytes.h"
#include "Junk/Assets/Pack.h"
#include "Junk/Cook/Cooker.h"
#include "MakersDozen/Tools/Cli/Commands.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/ClipExport.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Cli {
namespace {

constexpr float TOLERANCE = 2e-3f;

/// Makes a clip with `md motion generate`, builds a character with it, cooks the character and plays the clip.
class GeneratedClipTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::filesystem::remove_all(m_directory);
        std::filesystem::create_directories(m_directory);
        write(
            "walk.motion.json",
            R"({"formatVersion": 1, "name": "walk", "prompt": "a person walks forward", "seconds": 2.0,
                "path": [{"at": 0.0, "x": 0.0, "z": 0.0}, {"at": 2.0, "x": 0.5, "z": 2.0}]})");
        write("walker.character.json", R"({"formatVersion": 1, "name": "walker", "clips": ["walk.clip.json"]})");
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
        Command build;
        build.m_kind = CommandKind::BUILD;
        build.m_anny = MD_TEST_ANNY_MODEL;
        build.m_output = m_directory;
        build.m_specs = {m_directory / "walker.character.json"};
        const CommandOutcome built = runCommand(build);
        ASSERT_EQ(built.m_exitCode, 0) << built.m_errors.front();

        const auto clip = Motion::parseClipJson(Common::readFileText(m_directory / "walk.clip.json").value());
        ASSERT_TRUE(clip) << clip.error().m_message;
        m_clip = clip.value();
        cook();
    }

    void TearDown() override {
        std::filesystem::remove_all(m_directory);
    }

    std::filesystem::path m_directory = std::filesystem::temp_directory_path() / "md-generated-clip-test";
    Motion::MotionClip m_clip;
    std::unique_ptr<Junk::Animation::Animator> m_animator;

private:
    void write(const std::string& name, const std::string& text) const {
        ASSERT_TRUE(Common::writeFileText(m_directory / name, text));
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
        Junk::Animation::RootMotionOptions root{.m_translationXZ = true, .m_translationY = false, .m_yaw = false};
        for (std::size_t node = 0; node < pack.value().nodes().size(); ++node) {
            if (pack.value().name(pack.value().nodes()[node].m_name) == "root") {
                root.m_rootNode = static_cast<std::uint32_t>(node);
            }
        }
        Junk::Animation::AnimationLibrary library = Junk::Animation::readAnimationLibrary(pack.value());
        const auto nodes = static_cast<std::uint32_t>(library.m_rig.m_parents.size());
        m_animator = Junk::Animation::Animator::create(
            std::make_shared<const std::vector<Junk::Animation::AnimationClip>>(std::move(library.m_clips)), nodes);
        ASSERT_NE(m_animator, nullptr);
        const std::optional<std::uint32_t> walk = m_animator->findClip("walk");
        ASSERT_TRUE(walk.has_value());
        ASSERT_TRUE(m_animator->setRootMotion(root));
        ASSERT_TRUE(m_animator->play(*walk, Junk::Animation::PlayOptions{.m_loop = false}));
    }
};

TEST_F(GeneratedClipTest, PlaysItsPathAsRootMotionAndItsFootsteps) {
    ASSERT_NE(m_animator, nullptr);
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

}  // namespace
}  // namespace MakersDozen::Tools::Cli
