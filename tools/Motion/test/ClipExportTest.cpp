#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>
#include <utility>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/ClipExport.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Test::aboutY;

class ClipExportTest : public Test::ClipFixture {
protected:
    void SetUp() override {
        ClipFixture::SetUp();
        auto skeleton = annySkeleton(*m_model, Character::Phenotype{});
        ASSERT_TRUE(skeleton) << skeleton.error().m_message;
        m_body = std::move(skeleton).value();
    }

    /// Nine frames in which the root walks 0.8 m forward and the head turns a full circle about Y.
    [[nodiscard]] FittedClip turningClip() const {
        MotionClip clip = restClip(9);
        clip.m_name = "turn";
        clip.m_provenance = ClipProvenance{"cmu", "02_01", "CMU", "CMU Graphics Lab"};
        clip.m_contacts.assign(9, {true, false, false, false});
        for (std::size_t frame = 0; frame < 9; ++frame) {
            clip.m_rootPositions[frame].z += 0.1 * static_cast<double>(frame);
            Common::Mat3d& head = rotation(clip, frame, "head");
            head = aboutY(2.0 * std::numbers::pi * static_cast<double>(frame) / 8.0) * head;
        }
        auto fitted = fitClip(clip, m_body, FitOptions{.m_pinFeet = false});
        EXPECT_TRUE(fitted) << fitted.error().m_message;
        return std::move(fitted).value();
    }

    [[nodiscard]] std::uint32_t boneIndex(std::string_view name) const {
        return static_cast<std::uint32_t>(std::ranges::find(m_body.m_names, name) - m_body.m_names.begin());
    }

    Character::Skeleton m_body;
};

const Gltf::BoneTrack* findTrack(const Gltf::CharacterAnimation& animation, std::uint32_t bone) {
    const auto found = std::ranges::find(animation.m_tracks, bone, &Gltf::BoneTrack::m_bone);
    return found == animation.m_tracks.end() ? nullptr : &*found;
}

TEST_F(ClipExportTest, KeysEveryFrameOfEveryAnimatedBone) {
    const FittedClip fitted = turningClip();
    const Gltf::CharacterAnimation animation = toCharacterAnimation(fitted);
    EXPECT_EQ(animation.m_name, "turn");
    ASSERT_EQ(animation.m_tracks.size(), fitted.m_animatedBones.size());
    for (const Gltf::BoneTrack& track : animation.m_tracks) {
        EXPECT_EQ(track.m_rotations.size(), 9u);
        ASSERT_EQ(track.m_rotationTimes.size(), 9u);
        EXPECT_FLOAT_EQ(track.m_rotationTimes[8], static_cast<float>(8.0 * DATASET_FRAME_SECONDS));
    }
}

TEST_F(ClipExportTest, OnlyTheRootCarriesTranslations) {
    const Gltf::CharacterAnimation animation = toCharacterAnimation(turningClip());
    const Gltf::BoneTrack* root = findTrack(animation, boneIndex("root"));
    ASSERT_NE(root, nullptr);
    ASSERT_EQ(root->m_translations.size(), 9u);
    EXPECT_NEAR(root->m_translations[8][2] - root->m_translations[0][2], 0.8f, 1e-4f);
    const Gltf::BoneTrack* head = findTrack(animation, boneIndex("head"));
    ASSERT_NE(head, nullptr);
    EXPECT_TRUE(head->m_translations.empty());
}

TEST_F(ClipExportTest, KeysMatchTheFittedRotations) {
    const FittedClip fitted = turningClip();
    const Gltf::CharacterAnimation animation = toCharacterAnimation(fitted);
    const std::uint32_t headBone = boneIndex("head");
    const Gltf::BoneTrack* head = findTrack(animation, headBone);
    ASSERT_NE(head, nullptr);
    for (std::size_t frame = 0; frame < 9; ++frame) {
        const Common::Quatd q = Common::toQuat(fitted.m_locals[frame * fitted.m_boneCount + headBone].rotation);
        const auto& key = head->m_rotations[frame];
        const double dot = q.x * key[0] + q.y * key[1] + q.z * key[2] + q.w * key[3];
        EXPECT_NEAR(std::abs(dot), 1.0, 1e-5) << frame;
    }
}

TEST_F(ClipExportTest, NeighbouringKeysShareAHemisphere) {
    const Gltf::CharacterAnimation animation = toCharacterAnimation(turningClip());
    const Gltf::BoneTrack* head = findTrack(animation, boneIndex("head"));
    ASSERT_NE(head, nullptr);
    for (std::size_t frame = 1; frame < 9; ++frame) {
        const auto& a = head->m_rotations[frame - 1];
        const auto& b = head->m_rotations[frame];
        EXPECT_GT(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], 0.0f) << frame;
    }
}

TEST_F(ClipExportTest, ExtrasRecordProvenanceAndContacts) {
    const Gltf::CharacterAnimation animation = toCharacterAnimation(turningClip());
    const nlohmann::json& extras = animation.m_extras[CLIP_EXTRAS_KEY];
    EXPECT_EQ(extras["source"], "cmu");
    EXPECT_EQ(extras["take"], "02_01");
    EXPECT_EQ(extras["licence"], "CMU");
    ASSERT_EQ(extras["contacts"]["leftHeel"].size(), 9u);
    EXPECT_TRUE(extras["contacts"]["leftHeel"][0].get<bool>());
    EXPECT_FALSE(extras["contacts"]["rightToe"][0].get<bool>());
}

TEST_F(ClipExportTest, ExtrasSayWhetherAClipLoopsAndMayBeReleased) {
    FittedClip clip = turningClip();
    const nlohmann::json plain = toCharacterAnimation(clip).m_extras[CLIP_EXTRAS_KEY];
    EXPECT_FALSE(plain["loops"].get<bool>());
    EXPECT_FALSE(plain.contains("terms"));
    clip.m_loops = true;
    clip.m_provenance.m_terms = "demo";
    const nlohmann::json shown = toCharacterAnimation(clip).m_extras[CLIP_EXTRAS_KEY];
    EXPECT_TRUE(shown["loops"].get<bool>());
    EXPECT_EQ(shown["terms"], "demo");
}

TEST_F(ClipExportTest, EachFootLandingBecomesAFootstepEvent) {
    FittedClip clip = turningClip();
    const std::array<std::array<bool, FOOT_POINT_COUNT>, 9> contacts = {{
        {true, false, false, false},
        {true, false, false, false},
        {false, false, false, true},
        {false, false, true, true},
        {true, false, false, false},
        {true, true, false, false},
        {true, true, false, false},
        {false, false, true, false},
        {false, false, true, false},
    }};
    clip.m_contacts.assign(contacts.begin(), contacts.end());
    const Gltf::CharacterAnimation animation = toCharacterAnimation(clip);
    const nlohmann::json& events = animation.m_extras.at("junk.events");
    ASSERT_EQ(events.size(), 3u);
    const std::array<std::pair<std::size_t, const char*>, 3> expected = {{{2, "right"}, {4, "left"}, {7, "right"}}};
    for (std::size_t index = 0; index < expected.size(); ++index) {
        EXPECT_EQ(events[index]["name"], FOOTSTEP_EVENT);
        EXPECT_DOUBLE_EQ(
            events[index]["time"].get<double>(), static_cast<double>(expected[index].first) * clip.m_frameSeconds);
        EXPECT_EQ(events[index]["payload"], expected[index].second);
    }
}

TEST_F(ClipExportTest, TheAnimationWritesIntoAValidGlb) {
    Gltf::CharacterAsset asset;
    asset.m_name = "probe";
    asset.m_skeleton = m_body;
    asset.m_skeleton.m_joints = {0};
    Character::MeshVertex vertex;
    asset.m_mesh.m_vertices = {vertex, vertex, vertex};
    asset.m_mesh.m_indices = {0, 1, 2};
    asset.m_animations.push_back(toCharacterAnimation(turningClip()));
    const auto glb = Gltf::writeCharacterGlb(asset);
    ASSERT_TRUE(glb) << glb.error().m_message;
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
