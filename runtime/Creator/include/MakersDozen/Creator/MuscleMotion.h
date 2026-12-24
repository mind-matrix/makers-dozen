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

/// Contracts the muscles under bare skin. One that shortens swells and bunches up, more so the harder it works, one
/// that is stretched flattens, and all shake after the body when it lands or turns. Which muscle moves a vertex, how
/// much, and how far along the muscle it lies is in `body.mdca`.
class MuscleMotion final {
public:
    /// Reads the names of the muscles from `body.mdca`. Returns `nullptr`, after logging the reason, when one is
    /// unknown or `space` lacks a joint it moves with.
    [[nodiscard]] static std::unique_ptr<MuscleMotion> create(const ArrayFile& body, const BodySpace& space);

    /// Fits the muscles to `body`, whose `strength` is from 0 to 1. They are at rest at the next `advance`.
    void shape(const BodyShape& body, float strength);

    /// Moves the muscles on by `seconds`. `moved` takes points at rest to where each joint has moved them, and
    /// `efforts` is how hard each muscle works, from 0 to 1. Precondition: there are `size` efforts.
    void advance(float seconds, std::span<const Junk::Core::Transform> moved, std::span<const float> efforts);

    /// How far the muscle `muscle` swells where it is thickest, in metres; negative when it is stretched flat.
    [[nodiscard]] float swelling(std::size_t muscle) const;

    /// How far the muscle `muscle` bunches up towards the end it holds on to: the share of its swelling that end gains
    /// and the end it pulls loses. Negative when it bunches up towards the end it pulls.
    [[nodiscard]] float bunching(std::size_t muscle) const;

    /// How tense the muscle `muscle` is, from 0 to 1.
    [[nodiscard]] float tension(std::size_t muscle) const;

    /// How far the muscle `muscle` is behind where the body carries it.
    [[nodiscard]] Junk::Core::Vec3 behind(std::size_t muscle) const;

    /// How long and hard the body has been working, from 0, rested, to 1. It takes some seconds to rise and longer to
    /// fall.
    [[nodiscard]] float exertion() const noexcept;

    /// How many muscles there are, in the order of `body.mdca`.
    [[nodiscard]] std::size_t size() const noexcept;

private:
    enum class Kind : std::uint8_t {
        BICEPS,
        TRICEPS,
        DELTOID,
        BRACHIORADIALIS,
        EXTENSORS,
        FLEXORS,
        CHEST,
        ABDOMEN,
        OBLIQUE,
        BACK,
        TRAPEZIUS,
        SHOULDER_BLADE,
        SPINE,
        QUADRICEPS,
        HAMSTRINGS,
        CALF,
        SHIN,
        NECK,
        COUNT,
    };

    /// How a kind of muscle looks and moves.
    struct Look;

    struct Muscle {
        Kind m_kind = Kind::BICEPS;
        std::size_t m_side = 0;
        /// The ends of the limb or the part of the trunk it lies on.
        std::array<std::size_t, 2> m_limb{};
        /// The middle of the limb at rest.
        Junk::Core::Vec3 m_middle{};
        float m_shortening = 0.0f;
        float m_tension = 0.0f;
        /// Where the body carries its middle, where the muscle is, and how fast it moves.
        Junk::Core::Vec3 m_carried{};
        Junk::Core::Vec3 m_place{};
        Junk::Core::Vec3 m_velocity{};
    };

    /// How far the joints of one side are bent, in radians.
    struct Bends {
        float m_elbow = 0.0f;
        float m_armRaised = 0.0f;
        /// How far the upper arm points to the middle of the body and to the front, from -1 to 1.
        float m_armInwards = 0.0f;
        float m_armAhead = 0.0f;
        /// How far the chest is bent forwards, to this side, and turned away from it.
        float m_trunkForward = 0.0f;
        float m_trunkAside = 0.0f;
        float m_trunkAway = 0.0f;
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
    /// How much shorter a muscle is than when its joints are half bent, from -1, stretched, to 1.
    [[nodiscard]] static float shortening(Kind kind, const Bends& bends);
    [[nodiscard]] static const Look& lookOf(Kind kind);

    std::vector<Muscle> m_muscles;
    std::array<Side, 2> m_sides{};
    std::size_t m_pelvis = 0;
    std::size_t m_waist = 0;
    std::size_t m_chest = 0;
    std::size_t m_head = 0;
    std::vector<Junk::Core::Vec3> m_joints;
    float m_scale = 1.0f;
    float m_strength = 0.0f;
    float m_exertion = 0.0f;
    bool m_settles = true;
};

}  // namespace MakersDozen::Creator
