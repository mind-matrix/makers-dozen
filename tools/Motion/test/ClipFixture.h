#pragma once

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <string_view>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Motion::Test {

inline void expectNear(const Common::Vec3d& actual, const Common::Vec3d& expected, double tolerance = 1e-9) {
    EXPECT_NEAR(actual.x, expected.x, tolerance);
    EXPECT_NEAR(actual.y, expected.y, tolerance);
    EXPECT_NEAR(actual.z, expected.z, tolerance);
}

inline void expectNear(const Common::Mat3d& actual, const Common::Mat3d& expected, double tolerance = 1e-9) {
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 3; ++column) {
            EXPECT_NEAR(actual.m[row][column], expected.m[row][column], tolerance) << row << "," << column;
        }
    }
}

/// The rotation by `radians` about Z, written out.
inline Common::Mat3d aboutZ(double radians) {
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    return Common::fromColumns({c, s, 0.0}, {-s, c, 0.0}, {0.0, 0.0, 1.0});
}

/// The rotation by `radians` about X, written out.
inline Common::Mat3d aboutX(double radians) {
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    return Common::fromColumns({1.0, 0.0, 0.0}, {0.0, c, s}, {0.0, -s, c});
}

/// The rotation by `radians` about Y, written out.
inline Common::Mat3d aboutY(double radians) {
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    return Common::fromColumns({c, 0.0, -s}, {0.0, 1.0, 0.0}, {s, 0.0, c});
}

/// Loads the canonical skeleton and makes clips that hold its rest pose.
class ClipFixture : public ::testing::Test {
protected:
    void SetUp() override {
        auto model = Character::AnnyModel::create(MD_TEST_ANNY_MODEL);
        ASSERT_TRUE(model) << model.error().m_message;
        m_model = std::move(model).value();
        auto canonical = canonicalSkeleton(*m_model);
        ASSERT_TRUE(canonical) << canonical.error().m_message;
        m_canonical = std::move(canonical).value();
        m_rest = clipRestWorldPose(m_canonical);
    }

    /// `frames` frames of the rest pose, `frameSeconds` apart.
    [[nodiscard]] MotionClip restClip(std::size_t frames, double frameSeconds = DATASET_FRAME_SECONDS) const {
        MotionClip clip;
        clip.m_name = "rest";
        clip.m_frameSeconds = frameSeconds;
        clip.m_skeleton = m_canonical;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            clip.m_rootPositions.push_back(m_canonical.m_rest[0].translation);
            for (const Common::RigidTransform& rest : m_canonical.m_rest) {
                clip.m_rotations.push_back(rest.rotation);
            }
        }
        return clip;
    }

    [[nodiscard]] std::size_t bone(std::string_view name) const {
        const auto found = findBone(m_canonical, name);
        EXPECT_TRUE(found.has_value()) << name;
        return found.value_or(0);
    }

    [[nodiscard]] Common::Mat3d& rotation(MotionClip& clip, std::size_t frame, std::string_view name) const {
        return clip.m_rotations[frame * m_canonical.m_names.size() + bone(name)];
    }

    /// Turns the bone `name`, and what hangs from it, by `turn` in the world.
    void turnInWorld(MotionClip& clip, std::size_t frame, std::string_view name, const Common::Mat3d& turn) const {
        const auto parent = static_cast<std::size_t>(m_canonical.m_parents[bone(name)]);
        const Common::Mat3d above = clipWorldPose(clip, frame)[parent].rotation;
        rotation(clip, frame, name) = Common::transpose(above) * turn * above * rotation(clip, frame, name);
    }

    std::unique_ptr<Character::AnnyModel> m_model;
    ClipSkeleton m_canonical;
    std::vector<Common::RigidTransform> m_rest;
};

}  // namespace MakersDozen::Tools::Motion::Test
