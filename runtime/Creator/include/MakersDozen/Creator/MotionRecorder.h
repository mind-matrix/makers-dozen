#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Creator/MovingPart.h"
#include "MakersDozen/Creator/SoftMotion.h"
#include "MakersDozen/Creator/Soles.h"
#include "MakersDozen/Creator/WornCloth.h"
#include "MakersDozen/Export/ExportScene.h"
#include "MakersDozen/Export/JointFit.h"

namespace MakersDozen::Creator {

/// The character whose motion is recorded.
struct RecordedCharacter {
    const BodyShape* m_body = nullptr;
    Soles m_soles{};
    std::span<const WornCloth> m_clothes{};
    Expression m_expression{};
    /// The clips to perform, in this order; empty for all.
    std::vector<std::size_t> m_clips{};
};

/// A character that stands on the ground, and how it moves.
struct RecordedMotion {
    std::vector<Export::Joint> m_joints{};
    std::vector<Export::Clip> m_clips{};
    /// The meshes, in the order of the parts.
    std::vector<Export::Mesh> m_meshes{};
    /// Where all clips have the joints now and then.
    Export::JointMoments m_moments{};
};

/// Makes a rig of a character that other programs can play: performs every clip, writes down how the joints move, and
/// gives what swings and swells on it joints of its own, which come closest to what the character's shaders do. The
/// work is cut into short steps.
class MotionRecorder final {
public:
    /// Prepares to perform the clips of `library` with `character`, a body of `space` that consists of `parts` and
    /// whose soft parts are like `soft`. `space`, `library` and `character` must outlive the recorder. Returns
    /// `nullptr`, after logging the reason, when the rig lacks a joint.
    [[nodiscard]] static std::unique_ptr<MotionRecorder> create(
        const BodySpace& space,
        const MotionLibrary& library,
        const RecordedCharacter& character,
        const SoftMotion& soft,
        std::vector<MovingPart> parts);

    /// Goes on for a moment. Returns whether something is left to do.
    bool step();

    /// The share of the work that is done, from 0 to 1.
    [[nodiscard]] float progress() const noexcept;

    /// Hands over what was recorded. Precondition: `step` has returned `false`.
    [[nodiscard]] RecordedMotion finish();

private:
    /// A joint for a group of points.
    struct SoftJoint {
        std::size_t m_part = 0;
        SoftGroup m_group{};
        /// The points it is fitted to.
        std::vector<std::uint32_t> m_samples{};
        std::vector<Junk::Core::Vec3> m_rests{};
        Junk::Core::Vec3 m_middle{};
    };

    /// How far a point is from where its bones take it, in tenths of a millimetre.
    using Offset = std::array<std::int16_t, 3>;

    /// A clip being performed.
    struct Take {
        std::size_t m_clip = 0;
        bool m_loops = false;
        /// How many frames are played before the first that is kept, how many the clip has, and how many are kept past
        /// its end to fade into its start.
        std::size_t m_settles = 0;
        std::size_t m_frames = 0;
        std::size_t m_overlaps = 0;
        std::size_t m_played = 0;
        float m_speed = 0.0f;
        /// All joints of the first frame relative to their parents, then those of the next.
        std::vector<Junk::Core::Transform> m_locals{};
    };

    MotionRecorder(
        const BodySpace& space,
        const MotionLibrary& library,
        const RecordedCharacter& character,
        const SoftMotion& soft,
        std::vector<MovingPart> parts);

    void addSoftJoints();
    [[nodiscard]] std::size_t jointCount() const noexcept;
    /// How many clips are performed, and which of the library is the one `place`.
    [[nodiscard]] std::size_t clipCount() const noexcept;
    [[nodiscard]] std::size_t clipAt(std::size_t place) const;
    void begin(std::size_t clip);
    void playFrame();
    /// Writes down where the joints are.
    void keepFrame();
    /// Writes down where every point is.
    void keepMoment();
    /// Makes a clip of the take.
    void cut();
    [[nodiscard]] Export::Track trackOf(std::size_t joint, std::span<const Junk::Core::Transform> frames) const;
    /// Works out the influences of the next points.
    void bind();
    [[nodiscard]] Export::Influences bound(std::size_t part, std::uint32_t point) const;
    [[nodiscard]] std::vector<std::uint16_t> candidates(std::size_t part, std::uint32_t point) const;
    [[nodiscard]] std::vector<Export::Joint> joints(float lift) const;

    const BodySpace& m_space;
    const MotionLibrary& m_library;
    const RecordedCharacter& m_character;
    SoftMotion m_soft;
    std::unique_ptr<Animator> m_animator;
    std::vector<MovingPart> m_parts;
    std::vector<SoftJoint> m_softJoints;
    /// Where the soft joints take the points they carry from their places at rest, in the last frame played.
    std::vector<Junk::Core::Transform> m_softMoved;
    std::size_t m_standing = 0;
    Take m_take{};
    std::vector<Export::Clip> m_clips;
    std::size_t m_momentsPerClip = 1;
    Export::JointMoments m_moments{};
    /// For each part all points of the first moment, then those of the next. Empty for parts without a motion.
    std::vector<std::vector<Offset>> m_offsets;
    std::size_t m_boundPart = 0;
    std::size_t m_boundPoint = 0;
    bool m_isRecorded = false;
};

}  // namespace MakersDozen::Creator
