#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"

namespace MakersDozen::Creator {

/// Contracts the muscles that clothes leave bare: they swell with how far their joints are bent, and shake after the
/// body when it lands or turns. Which muscle moves a vertex, and how much, is in `body.mdca`.
class MuscleMotion final {
public:
    /// Reads the names of the muscles from `body.mdca`. Returns `nullptr`, after logging the reason, when one is
    /// unknown or `space` lacks a joint it moves with.
    [[nodiscard]] static std::unique_ptr<MuscleMotion> create(const ArrayFile& body, const BodySpace& space);

    /// Fits the muscles to `body`, whose `strength` is from 0 to 1. They are at rest at the next `advance`.
    void shape(const BodyShape& body, float strength);

    /// Moves the muscles on by `seconds`. `moved` takes points at rest to where each joint has moved them.
    void advance(float seconds, std::span<const Junk::Core::Transform> moved);

    /// How far the muscle `muscle` swells where it is thickest, in metres.
    [[nodiscard]] float swelling(std::size_t muscle) const;

    /// How far the muscle `muscle` is behind where the body carries it.
    [[nodiscard]] Junk::Core::Vec3 behind(std::size_t muscle) const;

    /// How many muscles there are, in the order of `body.mdca`.
    [[nodiscard]] std::size_t size() const noexcept;

private:
    enum class Kind : std::uint8_t {
        BICEPS,
        TRICEPS,
        FLEXORS,
        EXTENSORS,
        QUADRICEPS,
        HAMSTRINGS,
        CALF,
        NECK,
        COUNT,
    };

    struct Muscle {
        Kind m_kind = Kind::BICEPS;
        std::size_t m_side = 0;
        /// The ends of the limb it lies on.
        std::array<std::size_t, 2> m_limb{};
        /// The middle of the limb at rest.
        Junk::Core::Vec3 m_middle{};
        float m_swelling = 0.0f;
        /// Where the body carries its middle, where the muscle is, and how fast it moves.
        Junk::Core::Vec3 m_carried{};
        Junk::Core::Vec3 m_place{};
        Junk::Core::Vec3 m_velocity{};
    };

    /// How far the joints of one side are bent, in radians.
    struct Bends {
        float m_elbow = 0.0f;
        float m_armRaised = 0.0f;
        float m_thighForward = 0.0f;
        float m_knee = 0.0f;
        float m_ankleStretched = 0.0f;
        float m_headAway = 0.0f;
    };

    /// The joints of one side.
    struct Side {
        std::size_t m_shoulder = 0;
        std::size_t m_elbow = 0;
        std::size_t m_wrist = 0;
        std::size_t m_hip = 0;
        std::size_t m_knee = 0;
        std::size_t m_ankle = 0;
        std::size_t m_toes = 0;
    };

    MuscleMotion() = default;
    [[nodiscard]] Bends bendsOf(std::size_t side, std::span<const Junk::Core::Transform> moved) const;
    [[nodiscard]] static float contraction(Kind kind, const Bends& bends);

    std::vector<Muscle> m_muscles;
    std::array<Side, 2> m_sides{};
    std::size_t m_pelvis = 0;
    std::size_t m_chest = 0;
    std::size_t m_head = 0;
    std::vector<Junk::Core::Vec3> m_joints;
    float m_scale = 1.0f;
    float m_strength = 0.0f;
    bool m_settles = true;
};

}  // namespace MakersDozen::Creator
