#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string_view>
#include <utility>
#include <vector>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/ClipExport.h"
#include "MakersDozen/Tools/Motion/KeyReduction.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::Vec3d;
using Test::aboutX;

constexpr double DEGREE = std::numbers::pi / 180.0;
constexpr std::size_t FRAMES = 61;
constexpr std::size_t MOMENTS_PER_FRAME = 7;
/// What single-precision keys add to an error, in radians and metres.
constexpr double ROUNDING = 2e-6;

/// The local rotations and world places of every bone at one moment.
struct Moment {
    std::vector<Mat3d> m_rotations;
    std::vector<Vec3d> m_places;
};

struct Difference {
    double m_rotation = 0.0;
    double m_distance = 0.0;
};

class KeyReductionTest : public Test::ClipFixture {
protected:
    void SetUp() override {
        ClipFixture::SetUp();
        auto skeleton = annySkeleton(*m_model, Character::Phenotype{});
        ASSERT_TRUE(skeleton) << skeleton.error().m_message;
        m_body = std::move(skeleton).value();
    }

    [[nodiscard]] FittedClip fit(const MotionClip& clip) const {
        auto fitted = fitClip(clip, m_body, FitOptions{.m_pinFeet = false});
        EXPECT_TRUE(fitted) << fitted.error().m_message;
        return std::move(fitted).value();
    }

    /// A clip that walks forwards while every bone swings by `degrees` once a `period` frames, each out of step with
    /// the one before it.
    [[nodiscard]] MotionClip swinging(double degrees, double period) const {
        MotionClip clip = restClip(FRAMES);
        clip.m_contacts.assign(FRAMES, {false, false, false, false});
        for (std::size_t frame = 0; frame < FRAMES; ++frame) {
            const double turn = 2.0 * std::numbers::pi * static_cast<double>(frame) / period;
            clip.m_rootPositions[frame].z += 0.04 * static_cast<double>(frame);
            clip.m_rootPositions[frame].y += 0.02 * std::sin(2.0 * turn);
            for (std::size_t bone = 1; bone < m_canonical.m_names.size(); ++bone) {
                Mat3d& local = clip.m_rotations[frame * m_canonical.m_names.size() + bone];
                local = local * aboutX(degrees * DEGREE * std::sin(turn + 0.7 * static_cast<double>(bone)));
            }
        }
        return clip;
    }

    /// `animation` at `time`, sampled anew.
    [[nodiscard]] Moment play(const Gltf::CharacterAnimation& animation, double time) const {
        std::vector<RigidTransform> locals(m_body.m_names.size());
        for (std::size_t bone = 0; bone < locals.size(); ++bone) {
            const std::int32_t parent = m_body.m_parents[bone];
            locals[bone] = parent < 0 ? m_body.m_restPoses[bone]
                                      : Common::compose(
                                            Common::inverse(m_body.m_restPoses[static_cast<std::size_t>(parent)]),
                                            m_body.m_restPoses[bone]);
        }
        const auto segment = [&](const std::vector<float>& times) {
            const auto after = std::ranges::upper_bound(times, static_cast<float>(time));
            const std::size_t last =
                std::clamp<std::size_t>(static_cast<std::size_t>(after - times.begin()), 1, times.size() - 1);
            const double from = times[last - 1];
            return std::pair{last - 1, std::clamp((time - from) / (times[last] - from), 0.0, 1.0)};
        };
        const auto turnOf = [](const std::array<float, 4>& key) {
            return Common::toMat3(Common::normalize(Common::Quatd{key[0], key[1], key[2], key[3]}));
        };
        for (const Gltf::BoneTrack& track : animation.m_tracks) {
            const auto [key, weight] = segment(track.m_rotationTimes);
            locals[track.m_bone].rotation =
                slerp(turnOf(track.m_rotations[key]), turnOf(track.m_rotations[key + 1]), weight);
            if (!track.m_translations.empty()) {
                const auto [step, part] = segment(track.m_translationTimes);
                const std::array<float, 3>& a = track.m_translations[step];
                const std::array<float, 3>& b = track.m_translations[step + 1];
                locals[track.m_bone].translation =
                    Vec3d{a[0], a[1], a[2]} * (1.0 - part) + Vec3d{b[0], b[1], b[2]} * part;
            }
        }
        Moment moment;
        std::vector<RigidTransform> world(locals.size());
        for (std::size_t bone = 0; bone < locals.size(); ++bone) {
            const std::int32_t parent = m_body.m_parents[bone];
            world[bone] =
                parent < 0 ? locals[bone] : Common::compose(world[static_cast<std::size_t>(parent)], locals[bone]);
            moment.m_rotations.push_back(locals[bone].rotation);
            moment.m_places.push_back(world[bone].translation);
        }
        return moment;
    }

    /// The largest differences between the two animations at any of many moments: over all bones' rotations, and over
    /// the places of the wrists, ankles and toes.
    [[nodiscard]] Difference difference(const Gltf::CharacterAnimation& a, const Gltf::CharacterAnimation& b) const {
        constexpr std::array<std::string_view, 6> ENDS = {
            "wrist.L", "wrist.R", "foot.L", "foot.R", "toe2-1.L", "toe2-1.R"};
        Difference most;
        for (std::size_t step = 0; step <= (FRAMES - 1) * MOMENTS_PER_FRAME; ++step) {
            const double time =
                static_cast<double>(step) / static_cast<double>(MOMENTS_PER_FRAME) * DATASET_FRAME_SECONDS;
            const Moment first = play(a, time);
            const Moment second = play(b, time);
            for (std::size_t bone = 0; bone < first.m_rotations.size(); ++bone) {
                most.m_rotation = std::max(
                    most.m_rotation,
                    rotationAngle(Common::transpose(first.m_rotations[bone]) * second.m_rotations[bone]));
            }
            for (const std::string_view end : ENDS) {
                const auto bone =
                    static_cast<std::size_t>(std::ranges::find(m_body.m_names, end) - m_body.m_names.begin());
                most.m_distance =
                    std::max(most.m_distance, Common::length(first.m_places[bone] - second.m_places[bone]));
            }
        }
        return most;
    }

    [[nodiscard]] const Gltf::BoneTrack& track(const Gltf::CharacterAnimation& animation, std::string_view name) const {
        const auto bone = static_cast<std::uint32_t>(std::ranges::find(m_body.m_names, name) - m_body.m_names.begin());
        return *std::ranges::find(animation.m_tracks, bone, &Gltf::BoneTrack::m_bone);
    }

    Character::Skeleton m_body;
};

std::size_t rotationKeys(const Gltf::CharacterAnimation& animation) {
    std::size_t keys = 0;
    for (const Gltf::BoneTrack& track : animation.m_tracks) {
        keys += track.m_rotations.size();
    }
    return keys;
}

TEST_F(KeyReductionTest, AStillClipKeepsItsFirstAndLastKeys) {
    const FittedClip clip = fit(restClip(FRAMES));
    const Gltf::CharacterAnimation reduced = reduceKeys(clip, m_body);
    ASSERT_EQ(reduced.m_tracks.size(), clip.m_animatedBones.size());
    for (const Gltf::BoneTrack& track : reduced.m_tracks) {
        ASSERT_EQ(track.m_rotationTimes.size(), 2u);
        EXPECT_EQ(track.m_rotations.size(), 2u);
        EXPECT_FLOAT_EQ(track.m_rotationTimes[0], 0.0f);
        EXPECT_FLOAT_EQ(track.m_rotationTimes[1], static_cast<float>(60.0 * DATASET_FRAME_SECONDS));
    }
    EXPECT_EQ(track(reduced, "root").m_translations.size(), 2u);
}

TEST_F(KeyReductionTest, ASmoothClipPlaysTheSameWithFewerKeys) {
    const FittedClip clip = fit(swinging(20.0, 40.0));
    const Gltf::CharacterAnimation whole = toCharacterAnimation(clip);
    const Gltf::CharacterAnimation reduced = reduceKeys(clip, m_body);
    const Difference left = difference(whole, reduced);
    EXPECT_LE(left.m_rotation, 0.2 * DEGREE + ROUNDING);
    EXPECT_LE(left.m_distance, 0.002 + ROUNDING);
    EXPECT_LT(rotationKeys(reduced), rotationKeys(whole) * 2 / 3);
}

TEST_F(KeyReductionTest, AFastClipPlaysTheSame) {
    const FittedClip clip = fit(swinging(60.0, 5.0));
    const Difference left = difference(toCharacterAnimation(clip), reduceKeys(clip, m_body));
    EXPECT_LE(left.m_rotation, 0.2 * DEGREE + ROUNDING);
    EXPECT_LE(left.m_distance, 0.002 + ROUNDING);
}

TEST_F(KeyReductionTest, HandsAndFeetKeepTheirPlacesWhenBonesMayTurnMore) {
    const FittedClip clip = fit(swinging(20.0, 40.0));
    const KeyBounds bounds{.m_rotation = 5.0 * DEGREE, .m_distance = 0.003};
    const Difference left = difference(toCharacterAnimation(clip), reduceKeys(clip, m_body, bounds));
    EXPECT_LE(left.m_distance, 0.003 + ROUNDING);
    EXPECT_GT(left.m_rotation, 0.2 * DEGREE);
}

TEST_F(KeyReductionTest, KeysStayWhereAContactStartsAndEnds) {
    MotionClip resting = restClip(FRAMES);
    resting.m_contacts.assign(FRAMES, {false, false, false, false});
    for (std::size_t frame = 20; frame < 33; ++frame) {
        resting.m_contacts[frame][static_cast<std::size_t>(FootPoint::LEFT_HEEL)] = true;
    }
    const Gltf::CharacterAnimation reduced = reduceKeys(fit(resting), m_body);
    const std::vector<float> expected = {
        0.0f,
        static_cast<float>(20.0 * DATASET_FRAME_SECONDS),
        static_cast<float>(32.0 * DATASET_FRAME_SECONDS),
        static_cast<float>(60.0 * DATASET_FRAME_SECONDS)};
    for (const std::string_view bone : {"root", "upperleg01.L", "lowerleg01.L", "foot.L"}) {
        EXPECT_EQ(track(reduced, bone).m_rotationTimes, expected) << bone;
    }
    EXPECT_EQ(track(reduced, "root").m_translationTimes, expected);
    EXPECT_EQ(track(reduced, "upperleg01.R").m_rotationTimes.size(), 2u);
}

TEST_F(KeyReductionTest, KeptKeysAreThoseOfTheWholeClip) {
    const FittedClip clip = fit(swinging(20.0, 40.0));
    const Gltf::CharacterAnimation whole = toCharacterAnimation(clip);
    const Gltf::CharacterAnimation reduced = reduceKeys(clip, m_body);
    EXPECT_EQ(reduced.m_name, whole.m_name);
    EXPECT_EQ(reduced.m_extras, whole.m_extras);
    const Gltf::BoneTrack& all = track(whole, "lowerarm01.L");
    const Gltf::BoneTrack& kept = track(reduced, "lowerarm01.L");
    for (std::size_t key = 0; key < kept.m_rotationTimes.size(); ++key) {
        const auto frame = std::ranges::find(all.m_rotationTimes, kept.m_rotationTimes[key]);
        ASSERT_NE(frame, all.m_rotationTimes.end());
        EXPECT_EQ(
            kept.m_rotations[key], all.m_rotations[static_cast<std::size_t>(frame - all.m_rotationTimes.begin())]);
    }
}

TEST_F(KeyReductionTest, AClipOfTwoFramesStaysAsItIs) {
    const FittedClip clip = fit(restClip(2));
    EXPECT_EQ(track(reduceKeys(clip, m_body), "head").m_rotations.size(), 2u);
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
