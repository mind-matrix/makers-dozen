#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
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
#include "MakersDozen/Tools/Build/CharacterBuilder.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Gltf/CharacterGltf.h"
#include "MakersDozen/Tools/Motion/ClipExport.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Build {
namespace {

constexpr std::size_t FRAMES = 5;
constexpr double STRIDE = 0.1;
constexpr std::size_t LANDING_FRAME = 2;
constexpr float TOLERANCE = 1e-3f;

[[nodiscard]] std::optional<std::vector<std::byte>> noResource(const std::string&) {
    return std::nullopt;
}

/// Builds and cooks a character with three levels of detail that plays one clip, `walk`, in which the canonical body
/// holds its rest pose and moves 0.1 m forward (+Z) a frame while its left heel touches down at the third frame.
class CookedCharacterTest : public ::testing::Test {
protected:
    void SetUp() override {
        auto model = Character::AnnyModel::create(MD_TEST_ANNY_MODEL);
        ASSERT_TRUE(model) << model.error().m_message;
        auto regions = Surface::loadImage(std::filesystem::path(MD_TEST_ANNY_MODEL).parent_path() / SKIN_REGIONS_FILE);
        ASSERT_TRUE(regions) << regions.error().m_message;
        auto wardrobe = Surface::Wardrobe::create(MD_TEST_WARDROBE);
        ASSERT_TRUE(wardrobe) << wardrobe.error().m_message;

        const std::filesystem::path directory =
            std::filesystem::temp_directory_path() /
            ("md-cooked-character-test-" + std::string(testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::create_directories(directory);
        auto canonical = Motion::canonicalSkeleton(*model.value());
        ASSERT_TRUE(canonical) << canonical.error().m_message;
        Motion::MotionClip clip;
        clip.m_name = "walk";
        clip.m_skeleton = canonical.value();
        clip.m_provenance = Motion::ClipProvenance{"cmu", "16_15", "CMU", "CMU Graphics Lab Motion Capture Database"};
        for (std::size_t frame = 0; frame < FRAMES; ++frame) {
            Common::Vec3d root = clip.m_skeleton.m_rest[0].translation;
            root.z += STRIDE * static_cast<double>(frame);
            clip.m_rootPositions.push_back(root);
            for (const Common::RigidTransform& rest : clip.m_skeleton.m_rest) {
                clip.m_rotations.push_back(rest.rotation);
            }
            clip.m_contacts.push_back({frame >= LANDING_FRAME, false, false, false});
        }
        ASSERT_TRUE(Common::writeFileText(directory / "walk.clip.json", Motion::writeClipJson(clip)));
        auto spec = Character::parseCharacterSpec(
            R"({"formatVersion": 1, "name": "walker", "clips": ["walk.clip.json"], "lod": {"levels": 3}})");
        ASSERT_TRUE(spec) << spec.error().m_message;
        const auto built = buildCharacter(
            spec.value(),
            BuildResources{
                .m_model = model.value().get(),
                .m_skinRegions = &regions.value(),
                .m_wardrobe = wardrobe.value().get()},
            directory);
        std::filesystem::remove_all(directory);
        ASSERT_TRUE(built) << built.error().m_message;
        const auto glb = Gltf::writeCharacterGlb(built.value().m_asset);
        ASSERT_TRUE(glb) << glb.error().m_message;

        Junk::Cook::CookOptions options;
        options.m_textureMode = Junk::Cook::TextureMode::RGBA8;
        const auto cooked = Junk::Cook::cookScene(
            Junk::Cook::CookInput{.m_asset = glb.value(), .m_readResource = noResource},
            options,
            Junk::Cook::CookResources{.m_jobs = 1});
        ASSERT_TRUE(cooked) << cooked.error().m_message;
        Junk::Assets::PackReadResult pack =
            Junk::Assets::Pack::read(Junk::Assets::OwnedAssetBytes::create(cooked.value().m_pack));
        ASSERT_TRUE(pack) << Junk::Assets::describe(pack.error());
        for (std::size_t node = 0; node < pack.value().nodes().size(); ++node) {
            if (pack.value().name(pack.value().nodes()[node].m_name) == "root") {
                m_rootNode = static_cast<std::uint32_t>(node);
            }
        }
        m_meshLods = pack.value().meshLods().size();
        m_lodLevels = pack.value().lodLevels().size();
        Junk::Animation::AnimationLibrary library = Junk::Animation::readAnimationLibrary(pack.value());
        m_nodes = static_cast<std::uint32_t>(library.m_rig.m_parents.size());
        m_clips = std::make_shared<const std::vector<Junk::Animation::AnimationClip>>(std::move(library.m_clips));
    }

    /// An animator playing `walk` once, taking root motion as `options` says, on the `root` bone.
    [[nodiscard]] std::unique_ptr<Junk::Animation::Animator> walker(Junk::Animation::RootMotionOptions options) const {
        std::unique_ptr<Junk::Animation::Animator> animator = Junk::Animation::Animator::create(m_clips, m_nodes);
        EXPECT_NE(animator, nullptr);
        if (animator == nullptr) {
            return nullptr;
        }
        const std::optional<std::uint32_t> walk = animator->findClip("walk");
        EXPECT_TRUE(walk.has_value());
        options.m_rootNode = m_rootNode;
        EXPECT_TRUE(animator->setRootMotion(options));
        EXPECT_TRUE(animator->play(walk.value_or(0), Junk::Animation::PlayOptions{.m_loop = false}));
        return animator;
    }

    std::uint32_t m_rootNode = Junk::Assets::NO_INDEX;
    std::size_t m_meshLods = 0;
    std::size_t m_lodLevels = 0;
    std::uint32_t m_nodes = 0;
    std::shared_ptr<const std::vector<Junk::Animation::AnimationClip>> m_clips;
};

TEST_F(CookedCharacterTest, TheClipsRootPathComesOutAsRootMotion) {
    ASSERT_NE(m_rootNode, Junk::Assets::NO_INDEX);
    const auto animator = walker({.m_translationXZ = true, .m_translationY = false, .m_yaw = false});
    ASSERT_NE(animator, nullptr);
    const float seconds = static_cast<float>(Motion::DATASET_FRAME_SECONDS) * static_cast<float>(FRAMES - 1);
    for (std::size_t step = 0; step < 8; ++step) {
        animator->update(seconds / 8.0f);
    }
    const Junk::Animation::RootMotionDelta delta = animator->consumeRootMotion();
    EXPECT_NEAR(delta.m_translation.x, 0.0f, TOLERANCE);
    EXPECT_NEAR(delta.m_translation.y, 0.0f, TOLERANCE);
    EXPECT_NEAR(delta.m_translation.z, static_cast<float>(STRIDE * (FRAMES - 1)), TOLERANCE);
    EXPECT_EQ(animator->consumeRootMotion().m_translation.z, 0.0f);
}

TEST_F(CookedCharacterTest, HalfTheClipGivesHalfTheDistance) {
    ASSERT_NE(m_rootNode, Junk::Assets::NO_INDEX);
    const auto animator = walker({.m_translationXZ = true, .m_translationY = false, .m_yaw = true});
    ASSERT_NE(animator, nullptr);
    animator->update(static_cast<float>(Motion::DATASET_FRAME_SECONDS) * static_cast<float>(FRAMES - 1) / 2.0f);
    const Junk::Animation::RootMotionDelta delta = animator->consumeRootMotion();
    const float distance = std::hypot(delta.m_translation.x, delta.m_translation.z);
    EXPECT_NEAR(distance, static_cast<float>(STRIDE * (FRAMES - 1) / 2.0), TOLERANCE);
}

TEST_F(CookedCharacterTest, TheSpecsLevelsOfDetailReachThePack) {
    EXPECT_EQ(m_meshLods, 1u);
    EXPECT_EQ(m_lodLevels, 3u);
}

TEST_F(CookedCharacterTest, PlaybackReportsTheFootstepWhereTheLeftFootLands) {
    const auto animator = walker({.m_translationXZ = true, .m_translationY = false, .m_yaw = false});
    ASSERT_NE(animator, nullptr);
    const float landing = static_cast<float>(Motion::DATASET_FRAME_SECONDS) * static_cast<float>(LANDING_FRAME);
    animator->update(0.5f * landing);
    EXPECT_TRUE(animator->firedEvents().empty());
    animator->update(landing);
    ASSERT_EQ(animator->firedEvents().size(), 1u);
    EXPECT_EQ(animator->firedEvents()[0].m_event->m_name, Motion::FOOTSTEP_EVENT);
    EXPECT_EQ(animator->firedEvents()[0].m_event->m_payload, "left");
    EXPECT_NEAR(animator->firedEvents()[0].m_event->m_time, landing, TOLERANCE);
}

}  // namespace
}  // namespace MakersDozen::Tools::Build
