#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/JointLimits.h"

namespace MakersDozen::Creator {

/// One moment of a clip, for a body of any size. Distances are in units of the height of the hips over the ankles.
struct MotionSample {
    /// Each driven joint's turn relative to its parent.
    std::vector<Junk::Core::Quat> m_turns{};
    /// How far the hips are from where they are at rest.
    Junk::Core::Vec3 m_pelvis{};
    /// Where the feet are, left then right: along x and z where the ankle is from where its hip is at rest, along y how
    /// high the sole's lowest place is over the floor.
    std::array<Junk::Core::Vec3, 2> m_ankles{};
    /// How far apart the palms are held in front of the body, from 0, touching, to 1.
    float m_palmGap = 0.0f;
    /// How much the palms are brought together at `m_palmGap`, from 0, not at all, to 1.
    float m_palmHold = 0.0f;
    /// How fast the character travels forwards, in hip heights a second.
    float m_speed = 0.0f;
    /// How hard each muscle of `body.mdca` works, from 0 to 1.
    std::vector<float> m_efforts{};
};

/// The clips a character can play. Immutable.
class MotionLibrary final {
public:
    /// Reads `motion.mdca` for a rig of `jointCount` joints. Returns `nullptr`, after logging the reason, when it is
    /// incomplete.
    [[nodiscard]] static std::unique_ptr<MotionLibrary> create(const ArrayFile& file, std::size_t jointCount);

    [[nodiscard]] std::size_t clipCount() const noexcept;
    [[nodiscard]] std::string_view clipName(std::size_t clip) const;
    [[nodiscard]] std::optional<std::size_t> findClip(std::string_view name) const;
    /// Whether a clip is made to go on and on, rather than to be performed once.
    [[nodiscard]] bool loops(std::size_t clip) const;
    /// How long a clip lasts, in seconds.
    [[nodiscard]] float duration(std::size_t clip) const;
    /// The rig's joints the samples' turns are for.
    [[nodiscard]] std::span<const std::uint16_t> joints() const noexcept;
    /// How far the joints of the rig turn. Every clip stays within that.
    [[nodiscard]] const JointLimits& limits() const noexcept;

    /// The clip at `seconds`, which wraps around its end when `loops` and is held at its end otherwise. A clip whose
    /// last moment does not quite meet its first is eased into it when it loops.
    void sample(std::size_t clip, float seconds, bool loops, MotionSample& out) const;

private:
    struct Clip {
        std::string m_name{};
        std::size_t m_frames = 0;
        std::vector<Junk::Core::Quat> m_turns{};
        std::vector<Junk::Core::Vec3> m_pelvis{};
        std::vector<Junk::Core::Vec3> m_ankles{};
        /// For every frame, `MotionSample::m_palmGap` and `MotionSample::m_palmHold`. Empty when the hands are free.
        std::vector<float> m_palms{};
        /// For every frame, `MotionSample::m_efforts`, in 255ths.
        std::vector<std::uint8_t> m_efforts{};
        float m_speed = 0.0f;
        bool m_loops = false;
    };

    MotionLibrary() = default;

    std::vector<Clip> m_clips;
    std::vector<std::uint16_t> m_joints;
    std::unique_ptr<JointLimits> m_limits;
    float m_rate = 30.0f;
};

/// Blends `from` towards `to` by `share`, from 0 to 1, into `from`. Precondition: both hold as many turns and efforts.
void blend(MotionSample& from, const MotionSample& to, float share);

}  // namespace MakersDozen::Creator
