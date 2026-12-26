#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Animation/AnimationClip.h"
#include "Junk/Animation/Animator.h"
#include "Junk/Animation/Pose.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/JointLimits.h"

namespace MakersDozen::Creator {

/// What a clip moves: the joints of a body, and after them nodes for all else that a clip tells. A clip fits a body of
/// any size, as its distances are in units of how high the hips are over the ankles.
///
/// Each joint has its turn relative to its parent, and the first one's translation is how far the hips are from where
/// they are at rest. Of the other nodes only the translation counts.
struct MotionRig {
    Junk::Animation::Rig m_nodes{};
    /// How many joints there are. They come first, in the order of the body's.
    std::uint32_t m_joints = 0;
    /// Where the feet are, left then right: along x and z where the ankle is from where its hip is at rest, along y how
    /// high the sole's lowest place is over the floor.
    std::array<std::uint32_t, 2> m_ankles{};
    /// Along x how far apart the palms are held in front of the body, from 0, touching, to 1. Along y how much they are
    /// brought together that far, from 0, not at all, to 1.
    std::uint32_t m_palms = 0;
    /// Along z how fast the character travels forwards, a second.
    std::uint32_t m_travel = 0;
    /// Along x how far the left and the right hand may touch the body, from 0, as they are kept out of it, to 1.
    std::array<std::uint32_t, 2> m_hands{};
    /// The first of the muscles, in the order of `BodySpace::muscleNames`. Along x how hard each works, from 0 to 1.
    std::uint32_t m_muscles = 0;
    std::uint32_t m_muscleCount = 0;
};

/// The rig of the bodies of `space`.
[[nodiscard]] MotionRig motionRigOf(const BodySpace& space);

/// The clips characters can play.
class MotionLibrary final {
public:
    /// Reads `motion.mdca` for the bodies of `space`. Returns `nullptr`, after logging the reason, when it is
    /// incomplete.
    [[nodiscard]] static std::unique_ptr<MotionLibrary> create(const ArrayFile& file, const BodySpace& space);

    /// Adds the clips of another file, made by `creator_kit.py motion`, for the animators that are created from now on.
    /// Returns `false`, changing nothing and after logging the reason, when it is incomplete, is made for other bodies
    /// or has a clip of a name that is taken.
    [[nodiscard]] bool add(const ArrayFile& file);

    [[nodiscard]] const MotionRig& rig() const noexcept;
    /// The clips, for players of `rig`.
    [[nodiscard]] const std::shared_ptr<const std::vector<Junk::Animation::AnimationClip>>& clips() const noexcept;
    [[nodiscard]] std::size_t clipCount() const noexcept;
    [[nodiscard]] std::string_view clipName(std::size_t clip) const;
    [[nodiscard]] std::optional<std::size_t> findClip(std::string_view name) const;
    /// Whether a clip is made to go on and on, rather than to be performed once.
    [[nodiscard]] bool loops(std::size_t clip) const;
    /// How long a clip lasts, in seconds.
    [[nodiscard]] float duration(std::size_t clip) const;
    /// Whether `clip` moves `node` of the rig.
    [[nodiscard]] bool moves(std::size_t clip, std::uint32_t node) const;
    /// How far the joints of the rig turn. Every clip stays within that.
    [[nodiscard]] const JointLimits& limits() const noexcept;

    /// The part of the body from `joint` on, such as `spine02` for all above the waist or `clavicle.R` for the right
    /// arm, for a layer of `Animator::player` that moves nothing else. Null when there is no such joint.
    [[nodiscard]] std::shared_ptr<const Junk::Animation::BoneMask> partFrom(std::string_view joint) const;

    /// The pose of `clip` at `seconds`, which wraps around its end when `loops` and is held at its end otherwise. What
    /// the clip does not move is at rest.
    void sample(std::size_t clip, float seconds, bool loops, Junk::Animation::Pose& out) const;

private:
    MotionLibrary() = default;

    MotionRig m_rig;
    std::vector<std::string> m_jointNames;
    std::shared_ptr<const std::vector<Junk::Animation::AnimationClip>> m_clips;
    std::vector<bool> m_loops;
    std::unique_ptr<JointLimits> m_limits;
};

}  // namespace MakersDozen::Creator
