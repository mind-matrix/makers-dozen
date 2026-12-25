#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Motion {

/// How a clip is fitted to a character.
struct FitOptions {
    /// Whether to pin the feet where the clip says they touch the ground, bending the legs to reach.
    bool m_pinFeet = true;
    /// The frames over which a pin fades in before a contact and out after it.
    std::size_t m_rampFrames = 2;
    /// Whether the clip plays over and over, its last frame its first moved on by one pass. A foot planted across the
    /// seam is then pinned to one place on both of its sides, and the fades run across it.
    bool m_loops = false;
};

/// A clip fitted to one character's skeleton: a transform for every bone of the character at every frame.
struct FittedClip {
    std::string m_name;
    double m_frameSeconds = DATASET_FRAME_SECONDS;
    /// The character's bones the clip animates, in skeleton order; the rest hold their rest transforms.
    std::vector<std::uint32_t> m_animatedBones;
    /// The number of the character's bones.
    std::size_t m_boneCount = 0;
    /// Each bone's transform relative to its parent (the root's in the world), frame-major over all the
    /// character's bones.
    std::vector<Common::RigidTransform> m_locals;
    /// The clip's foot contacts, in `FootPoint` order.
    std::vector<std::array<bool, FOOT_POINT_COUNT>> m_contacts;
    ClipProvenance m_provenance;
    /// Whether the clip was fitted to play over and over.
    bool m_loops = false;
};

/// Fits `clip` to `character` (all of a character's bones, as `annySkeleton` or a build gives them).
///
/// Each bone the clip animates turns from its own rest pose as much as the canonical bone turns from the canonical
/// rest pose, so rotations carry over whatever the character's proportions; bones keep their own lengths. The root's
/// path away from its rest place is scaled by the ratio of the two hip heights, so steps fit the legs. With
/// `m_pinFeet`, each foot that touches the ground holds the place where it lands (its mean position over the contact)
/// and the hip and knee bend to reach it, the foot keeping its own orientation; a toe-only contact holds the toe. A
/// character with fingers holds them in the clip's hand pose (`MotionClip::m_hands`), as far as its joints allow. Fails
/// with `INVALID_ARGUMENT` when the character lacks a bone of the clip or a leg bone.
[[nodiscard]] Common::ToolResult<FittedClip>
fitClip(const MotionClip& clip, const Character::Skeleton& character, const FitOptions& options = {});

/// The number of frames of `clip`.
[[nodiscard]] std::size_t frameCount(const FittedClip& clip) noexcept;

/// The world transforms of every bone of `character` at `frame` of `clip`.
[[nodiscard]] std::vector<Common::RigidTransform>
fittedWorldPose(const FittedClip& clip, const Character::Skeleton& character, std::size_t frame);

/// How far feet slide while they should hold still.
struct FootSlide {
    /// The largest distance across the ground a foot point moves from where it lands during one contact, in metres.
    double m_maximumDrift = 0.0;
    /// The mean speed across the ground of the foot points while they touch it, in metres per second.
    double m_meanSpeed = 0.0;
    /// How many point-frames of contact were measured.
    std::size_t m_contactFrames = 0;
};

/// Measures the foot slide of `clip` on `character`: the ankle during heel contacts and the toe during toe
/// contacts. In a clip that loops, a contact goes on across the seam.
[[nodiscard]] FootSlide measureFootSlide(const FittedClip& clip, const Character::Skeleton& character);

}  // namespace MakersDozen::Tools::Motion
