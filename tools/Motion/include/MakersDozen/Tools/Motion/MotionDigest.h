#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Motion {

/// How a body gets along the ground.
enum class Gait : std::uint8_t {
    STILL,
    WALK,
    /// Between a walk and a run in speed, without clear flight.
    FAST_WALK,
    RUN,
};

/// Which way a body goes, seen from itself.
enum class Direction : std::uint8_t {
    FORWARD,
    BACKWARD,
    LEFT,
    RIGHT,
};

/// How a body holds itself in one frame.
enum class Posture : std::uint8_t {
    STANDING,
    /// The hips up and the trunk tipped over.
    BENT,
    /// The hips low, above the feet.
    CROUCHING,
    /// The hips low, behind the feet.
    SITTING,
    KNEELING,
    LYING_FACE_UP,
    LYING_FACE_DOWN,
};

/// The two sides of a body, as an index into the pairs of a `MotionDigest`.
enum class Side : std::uint8_t {
    LEFT,
    RIGHT,
};

/// A stretch of a clip with one gait in one direction, by frames `[m_first, m_last)`.
struct MotionPhase {
    std::size_t m_first = 0;
    std::size_t m_last = 0;
    Gait m_gait = Gait::STILL;
    /// Which way the body goes; means nothing while it is still.
    Direction m_direction = Direction::FORWARD;
    /// How far the heading turns over the phase, in degrees, to the left when positive.
    double m_turn = 0.0;
};

/// A few facts about a clip, from its joints alone. Lengths are in metres, times in seconds and angles in degrees.
struct MotionDigest {
    double m_seconds = 0.0;
    /// The body's mean speed along the ground.
    double m_speed = 0.0;
    /// How far the body goes each way, by `Direction`, seen from itself.
    std::array<double, 4> m_travelled{};
    /// How far the heading has turned at the end, to the left when positive.
    double m_turn = 0.0;
    /// The furthest the heading turns to each side from where it was at any earlier time, by `Side`.
    std::array<double, 2> m_turnedTo{};
    /// How often a foot comes down.
    double m_stepsPerSecond = 0.0;
    /// The side whose foot first leaves the ground.
    std::optional<Side> m_firstFoot;
    /// The longest time the body is in the air: both feet off the ground, the hips going up and coming down.
    double m_longestFlight = 0.0;
    /// The part of the clip in which the body is in the air, from 0 to 1.
    double m_flightShare = 0.0;
    /// The highest each hand gets above the ground, by `Side`.
    std::array<double, 2> m_highestHand{};
    /// How far each hand and each foot moves in all, seen from the hips, by `Side`.
    std::array<double, 2> m_handTravel{};
    std::array<double, 2> m_footTravel{};
    /// The lowest the hips get, as a part of their height at rest.
    double m_lowestHips = 0.0;
    /// The least height of the lower foot above its height at rest: a body on a step or a chair stays above the ground.
    double m_footClearance = 0.0;
    Posture m_startPosture = Posture::STANDING;
    Posture m_endPosture = Posture::STANDING;
    std::vector<MotionPhase> m_phases;
};

/// The name of `gait` as digests write it, such as `fast walk`.
[[nodiscard]] std::string_view gaitName(Gait gait) noexcept;

/// The name of `direction` as digests write it, such as `backward`.
[[nodiscard]] std::string_view directionName(Direction direction) noexcept;

/// The name of `posture` as digests write it, such as `lying face up`.
[[nodiscard]] std::string_view postureName(Posture posture) noexcept;

/// The facts of `clip`. Fails with `INVALID_ARGUMENT` when it has no frames or lacks a bone the facts are read from.
[[nodiscard]] Common::ToolResult<MotionDigest> clipDigest(const MotionClip& clip);

/// `digest` in short English phrases, each a fact, for whoever writes the captions.
[[nodiscard]] std::vector<std::string> digestText(const MotionDigest& digest);

/// What `caption` says that `digest` contradicts, each a sentence: a turn, a way to go or a limb on the wrong side, a
/// way forwards or backwards the body does not go, and a walk that is a run or the other way round. Words that are not
/// about where the body goes, as in `leans forward`, do not count.
[[nodiscard]] std::vector<std::string> captionDisagreements(std::string_view caption, const MotionDigest& digest);

}  // namespace MakersDozen::Tools::Motion
