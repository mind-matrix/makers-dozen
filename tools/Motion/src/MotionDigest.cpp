#include "MakersDozen/Tools/Motion/MotionDigest.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <span>
#include <utility>

#include "MakersDozen/Tools/Motion/Cleanup.h"
#include "MakersDozen/Tools/Motion/MotionFeatures.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::RigidTransform;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

constexpr double DEGREES = 180.0 / std::numbers::pi;
constexpr double FULL_TURN = 2.0 * std::numbers::pi;

/// Below this speed, in metres per second, a body stands; above the others it walks fast and runs.
constexpr double STILL_SPEED = 0.25;
constexpr double FAST_WALK_SPEED = 1.7;
constexpr double RUN_SPEED = 2.3;
/// A fast walk with this part of its time in flight is a run.
constexpr double RUN_FLIGHT = 0.08;
/// The least time a phase lasts, in seconds; a shorter one joins the one before.
constexpr double SHORTEST_PHASE = 0.5;
/// How far a foot point must be above its rest height to be off the ground, in metres.
constexpr double OFF_GROUND = 0.05;
/// The part of what a body in free flight rises between take-off and landing that counts as flight, and gravity in
/// metres per second squared.
constexpr double FREE_RISE = 0.5;
constexpr double GRAVITY = 9.81;
/// The least time in the air worth telling, in seconds.
constexpr double LONG_FLIGHT = 0.2;

/// Where postures part: the hips' height as a part of that at rest, the trunk's upward part, a knee's height and the
/// distance the feet are ahead of the hips, both in metres.
constexpr double LOW_HIPS = 0.8;
constexpr double LYING_HIPS = 0.45;
constexpr double LYING_TRUNK = 0.5;
constexpr double BENT_TRUNK = 0.7;
constexpr double KNEELING_KNEE = 0.17;
constexpr double SITTING_FEET = 0.28;

/// What a caption may claim before a digest contradicts it: a distance gone and a turn made, in metres and degrees; how
/// much busier the other limb is, and how much of its travel an idle one makes, both as ratios; and how much higher a
/// raised hand is, in metres.
constexpr double CLAIMED_DISTANCE = 0.3;
constexpr double CLAIMED_TURN = 25.0;
constexpr double BUSIER_LIMB = 1.3;
constexpr double IDLE_LIMB = 0.25;
constexpr double HIGHER_HAND = 0.1;

constexpr std::array<std::string_view, 2> SIDE_NAMES = {"left", "right"};

constexpr std::array<std::string_view, 13> WALK_WORDS = {
    "walk",
    "walks",
    "walking",
    "walked",
    "stroll",
    "strolls",
    "strolling",
    "sneak",
    "sneaks",
    "sneaking",
    "wander",
    "wanders",
    "wandering"};
constexpr std::array<std::string_view, 9> RUN_WORDS =
    {"run", "runs", "running", "jog", "jogs", "jogging", "sprint", "sprints", "sprinting"};
constexpr std::array<std::string_view, 20> GO_WORDS = {"step",     "steps",     "stepping",  "move",         "moves",
                                                       "moving",   "go",        "goes",      "going",        "march",
                                                       "marches",  "marching",  "backs",     "sidestep",     "shuffle",
                                                       "shuffles", "shuffling", "sidesteps", "sidestepping", "travels"};
constexpr std::array<std::string_view, 16> TURN_WORDS = {
    "turn",
    "turns",
    "turning",
    "turned",
    "spin",
    "spins",
    "spinning",
    "rotate",
    "rotates",
    "rotating",
    "veer",
    "veers",
    "veering",
    "curve",
    "curves",
    "curving"};
constexpr std::array<std::string_view, 6> HAND_WORDS = {"hand", "hands", "arm", "fist", "elbow", "wrist"};
constexpr std::array<std::string_view, 7> FOOT_WORDS = {"foot", "leg", "knee", "toe", "heel", "thigh", "shin"};
constexpr std::array<std::string_view, 12> TRUNK_WORDS = {
    "head",
    "look",
    "looks",
    "looking",
    "lean",
    "leans",
    "leaning",
    "bend",
    "bends",
    "bending",
    "shoulder",
    "shoulders"};
constexpr std::array<std::string_view, 2> FORWARD_WORDS = {"forward", "forwards"};
constexpr std::array<std::string_view, 2> BACKWARD_WORDS = {"backward", "backwards"};
constexpr std::array<std::string_view, 2> PLACE_WORDS = {"place", "spot"};
constexpr std::array<std::string_view, 5> CLAUSE_WORDS = {"then", "and", "while", "before", "after"};
constexpr std::string_view CLAUSE_MARKS = ",.;:";

using Clause = std::vector<std::string>;

struct DigestBones {
    std::array<std::size_t, 2> m_hands{};
    std::array<std::size_t, 2> m_feet{};
    std::array<std::size_t, 2> m_knees{};
    std::size_t m_neck = 0;
};

[[nodiscard]] std::optional<DigestBones> findBones(const ClipSkeleton& skeleton) {
    constexpr std::array<std::string_view, 9> NAMES = {
        "wrist.L", "wrist.R", "foot.L", "foot.R", "lowerleg01.L", "lowerleg01.R", "neck01", "toe2-1.L", "toe2-1.R"};
    std::array<std::size_t, NAMES.size()> found{};
    for (std::size_t i = 0; i < NAMES.size(); ++i) {
        const std::optional<std::size_t> bone = findBone(skeleton, NAMES[i]);
        if (!bone) {
            return std::nullopt;
        }
        found[i] = *bone;
    }
    return DigestBones{{found[0], found[1]}, {found[2], found[3]}, {found[4], found[5]}, found[6]};
}

[[nodiscard]] double planarLength(const Vec3d& v) {
    return std::hypot(v.x, v.z);
}

/// `v` seen from a body with heading `heading`: x towards its left and z forwards.
[[nodiscard]] Vec3d seenFrom(const Vec3d& v, double heading) {
    const double c = std::cos(heading);
    const double s = std::sin(heading);
    return Vec3d{v.x * c - v.z * s, v.y, v.x * s + v.z * c};
}

/// The joints of a clip that its facts are read from, frame by frame.
struct Track {
    std::vector<std::vector<RigidTransform>> m_world;
    /// The heading, without jumps of a full turn.
    std::vector<double> m_heading;
    /// The body's velocity along the ground seen from itself, one per step between frames.
    std::vector<Vec3d> m_velocity;
    /// How far the lowest point of each foot is above its rest height.
    std::vector<std::array<double, 2>> m_footHeight;
    /// Whether the body is in the air: both feet off the ground and the hips on a throw's path, up and down again. Feet
    /// that merely float above the ground, as in a capture fitted to another body, do not count.
    std::vector<bool> m_inFlight;
    double m_frameSeconds = 0.0;
};

/// Fills `track.m_inFlight` from the heights of the feet and the hips.
void findFlights(Track& track) {
    const std::size_t frames = track.m_footHeight.size();
    const auto isUp = [&](std::size_t frame) { return std::ranges::min(track.m_footHeight[frame]) > OFF_GROUND; };
    const auto hips = [&](std::size_t frame) { return track.m_world[frame][0].translation.y; };
    track.m_inFlight.assign(frames, false);
    for (std::size_t first = 0; first < frames; ++first) {
        std::size_t last = first;
        while (last < frames && isUp(last)) {
            ++last;
        }
        if (last == first) {
            continue;
        }
        const std::size_t before = first > 0 ? first - 1 : 0;
        const std::size_t after = std::min(last, frames - 1);
        const double seconds = static_cast<double>(after - before) * track.m_frameSeconds;
        const double rise = hips(before + (after - before) / 2) - 0.5 * (hips(before) + hips(after));
        if (rise >= FREE_RISE * GRAVITY * seconds * seconds / 8.0) {
            std::fill_n(track.m_inFlight.begin() + static_cast<std::ptrdiff_t>(first), last - first, true);
        }
        first = last;
    }
}

[[nodiscard]] Track follow(const MotionClip& clip) {
    Track track;
    track.m_frameSeconds = clip.m_frameSeconds;
    const auto rest = footPoints(clip.m_skeleton, clipRestWorldPose(clip.m_skeleton));
    const std::vector<Vec3d> path = smoothRootPath(clip.m_rootPositions, clip.m_frameSeconds);
    for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
        track.m_world.push_back(clipWorldPose(clip, frame));
        const auto points = footPoints(clip.m_skeleton, track.m_world.back());
        track.m_footHeight.push_back(
            {std::min(points[0].y - rest[0].y, points[1].y - rest[1].y),
             std::min(points[2].y - rest[2].y, points[3].y - rest[3].y)});
        double heading = rootHeading(clip, frame);
        if (frame > 0) {
            const double before = track.m_heading.back();
            heading += FULL_TURN * std::round((before - heading) / FULL_TURN);
            track.m_velocity.push_back(seenFrom((path[frame] - path[frame - 1]) / clip.m_frameSeconds, before));
        }
        track.m_heading.push_back(heading);
    }
    findFlights(track);
    return track;
}

[[nodiscard]] Direction directionOf(const Vec3d& velocity) {
    if (std::abs(velocity.z) >= std::abs(velocity.x)) {
        return velocity.z >= 0.0 ? Direction::FORWARD : Direction::BACKWARD;
    }
    return velocity.x >= 0.0 ? Direction::LEFT : Direction::RIGHT;
}

[[nodiscard]] Gait gaitOf(double speed, double flight) {
    if (speed < STILL_SPEED) {
        return Gait::STILL;
    }
    if (speed >= RUN_SPEED || (speed >= FAST_WALK_SPEED && flight >= RUN_FLIGHT)) {
        return Gait::RUN;
    }
    return speed >= FAST_WALK_SPEED ? Gait::FAST_WALK : Gait::WALK;
}

/// Whether two phases, not yet told walk from run, stand or go the same way.
[[nodiscard]] bool alike(const MotionPhase& a, const MotionPhase& b) {
    const bool still = a.m_gait == Gait::STILL;
    return still == (b.m_gait == Gait::STILL) && (still || a.m_direction == b.m_direction);
}

/// The stretches in which the body keeps standing or keeps going one way, each at least `SHORTEST_PHASE` long unless
/// the clip is shorter.
[[nodiscard]] std::vector<MotionPhase> findPhases(const Track& track) {
    const std::size_t steps = track.m_velocity.size();
    std::vector<MotionPhase> stretches;
    for (std::size_t step = 0; step < steps; ++step) {
        const Vec3d& velocity = track.m_velocity[step];
        const Gait gait = planarLength(velocity) < STILL_SPEED ? Gait::STILL : Gait::WALK;
        const MotionPhase now{step, step + 1, gait, directionOf(velocity), 0.0};
        if (!stretches.empty() && alike(stretches.back(), now)) {
            stretches.back().m_last = now.m_last;
        } else {
            stretches.push_back(now);
        }
    }
    const auto shortest = static_cast<std::size_t>(std::ceil(SHORTEST_PHASE / track.m_frameSeconds));
    std::vector<MotionPhase> phases;
    for (const MotionPhase& stretch : stretches) {
        const bool brief = stretch.m_last - stretch.m_first < shortest;
        if (phases.empty() && brief) {
            continue;
        }
        if (!phases.empty() && (brief || alike(phases.back(), stretch))) {
            phases.back().m_last = stretch.m_last;
            continue;
        }
        phases.push_back(stretch);
    }
    if (phases.empty() && !stretches.empty()) {
        phases.push_back(*std::ranges::max_element(
            stretches, {}, [](const MotionPhase& stretch) { return stretch.m_last - stretch.m_first; }));
        phases.front().m_last = steps;
    }
    if (!phases.empty()) {
        phases.front().m_first = 0;
    }
    for (MotionPhase& phase : phases) {
        double speed = 0.0;
        double flight = 0.0;
        for (std::size_t step = phase.m_first; step < phase.m_last; ++step) {
            speed += planarLength(track.m_velocity[step]);
            flight += track.m_inFlight[step] ? 1.0 : 0.0;
        }
        const double length = static_cast<double>(phase.m_last - phase.m_first);
        phase.m_gait = gaitOf(speed / length, flight / length);
        phase.m_turn = (track.m_heading[phase.m_last] - track.m_heading[phase.m_first]) * DEGREES;
    }
    if (!phases.empty()) {
        phases.back().m_last = steps + 1;
    }
    return phases;
}

[[nodiscard]] Posture
postureAt(const MotionClip& clip, const Track& track, const DigestBones& bones, std::size_t frame) {
    const std::vector<RigidTransform>& world = track.m_world[frame];
    const double hips = world[0].translation.y / clip.m_skeleton.m_rest[0].translation.y;
    const double trunk = Common::normalize(world[bones.m_neck].translation - world[0].translation).y;
    if (hips < LYING_HIPS && std::abs(trunk) < LYING_TRUNK) {
        const Vec3d front =
            world[0].rotation * (Common::transpose(clip.m_skeleton.m_rest[0].rotation) * Vec3d{0.0, 0.0, 1.0});
        return front.y >= 0.0 ? Posture::LYING_FACE_UP : Posture::LYING_FACE_DOWN;
    }
    if (hips >= LOW_HIPS) {
        return trunk < BENT_TRUNK ? Posture::BENT : Posture::STANDING;
    }
    if (std::min(world[bones.m_knees[0]].translation.y, world[bones.m_knees[1]].translation.y) < KNEELING_KNEE) {
        return Posture::KNEELING;
    }
    const Vec3d feet = (world[bones.m_feet[0]].translation + world[bones.m_feet[1]].translation) * 0.5;
    const bool ahead = seenFrom(feet - world[0].translation, track.m_heading[frame]).z > SITTING_FEET;
    return ahead ? Posture::SITTING : Posture::CROUCHING;
}

/// How far the bone at `bone` moves in all, seen from the hips and their heading.
[[nodiscard]] double travelOf(const Track& track, std::size_t bone) {
    const auto place = [&](std::size_t frame) {
        const std::vector<RigidTransform>& world = track.m_world[frame];
        return seenFrom(world[bone].translation - world[0].translation, track.m_heading[frame]);
    };
    double travel = 0.0;
    for (std::size_t frame = 1; frame < track.m_world.size(); ++frame) {
        travel += Common::length(place(frame) - place(frame - 1));
    }
    return travel;
}

/// Fills what `digest` says about where the body goes and turns.
void readPath(const Track& track, MotionDigest& digest) {
    const auto went = [&](Direction direction, double distance) {
        digest.m_travelled[static_cast<std::size_t>(direction)] += std::max(distance, 0.0);
    };
    for (const Vec3d& velocity : track.m_velocity) {
        digest.m_speed += planarLength(velocity) / static_cast<double>(track.m_velocity.size());
        went(Direction::FORWARD, velocity.z * track.m_frameSeconds);
        went(Direction::BACKWARD, -velocity.z * track.m_frameSeconds);
        went(Direction::LEFT, velocity.x * track.m_frameSeconds);
        went(Direction::RIGHT, -velocity.x * track.m_frameSeconds);
    }
    digest.m_turn = (track.m_heading.back() - track.m_heading.front()) * DEGREES;
    double least = track.m_heading.front();
    double most = track.m_heading.front();
    for (const double heading : track.m_heading) {
        digest.m_turnedTo[0] = std::max(digest.m_turnedTo[0], (heading - least) * DEGREES);
        digest.m_turnedTo[1] = std::max(digest.m_turnedTo[1], (most - heading) * DEGREES);
        least = std::min(least, heading);
        most = std::max(most, heading);
    }
}

/// Fills what `digest` says about when the feet touch the ground.
void readFeet(const Track& track, MotionDigest& digest) {
    const auto isDown = [&](std::size_t frame, std::size_t side) {
        return track.m_footHeight[frame][side] <= OFF_GROUND;
    };
    const std::size_t frames = track.m_footHeight.size();
    std::size_t landings = 0;
    std::size_t flying = 0;
    std::size_t longest = 0;
    std::size_t inAir = 0;
    digest.m_footClearance = std::ranges::min(track.m_footHeight.front());
    for (std::size_t frame = 0; frame < frames; ++frame) {
        digest.m_footClearance = std::min(digest.m_footClearance, std::ranges::min(track.m_footHeight[frame]));
        for (std::size_t side = 0; frame > 0 && side < SIDE_NAMES.size(); ++side) {
            const bool now = isDown(frame, side);
            const bool before = isDown(frame - 1, side);
            landings += now && !before ? 1 : 0;
            if (!now && before && !digest.m_firstFoot) {
                digest.m_firstFoot = static_cast<Side>(side);
            }
        }
        inAir = track.m_inFlight[frame] ? inAir + 1 : 0;
        flying += inAir > 0 ? 1 : 0;
        longest = std::max(longest, inAir);
    }
    digest.m_stepsPerSecond = digest.m_seconds > 0.0 ? static_cast<double>(landings) / digest.m_seconds : 0.0;
    digest.m_longestFlight = static_cast<double>(longest) * track.m_frameSeconds;
    digest.m_flightShare = static_cast<double>(flying) / static_cast<double>(frames);
}

[[nodiscard]] std::string number(double value, int decimals) {
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), "%.*f", decimals, value);
    return text.data();
}

[[nodiscard]] bool has(std::span<const std::string_view> words, std::string_view word) {
    return std::ranges::find(words, word) != words.end();
}

[[nodiscard]] bool hasAny(const Clause& clause, std::span<const std::string_view> words) {
    return std::ranges::any_of(clause, [&](const std::string& word) { return has(words, word); });
}

[[nodiscard]] bool hasWord(const Clause& clause, std::string_view word) {
    return std::ranges::find(clause, word) != clause.end();
}

/// The words of `caption` in lower case, cut at punctuation and at words such as `then`.
[[nodiscard]] std::vector<Clause> findClauses(std::string_view caption) {
    std::vector<Clause> clauses(1);
    std::string word;
    const auto endWord = [&] {
        if (has(CLAUSE_WORDS, word)) {
            clauses.emplace_back();
        } else if (!word.empty()) {
            clauses.back().push_back(word);
        }
        word.clear();
    };
    for (const char character : caption) {
        if (std::isalnum(static_cast<unsigned char>(character)) != 0) {
            word.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
            continue;
        }
        endWord();
        if (CLAUSE_MARKS.find(character) != std::string_view::npos) {
            clauses.emplace_back();
        }
    }
    endWord();
    return clauses;
}

/// Whether `clause` is about the whole body going somewhere.
[[nodiscard]] bool goesSomewhere(const Clause& clause) {
    return (hasAny(clause, WALK_WORDS) || hasAny(clause, RUN_WORDS) || hasAny(clause, GO_WORDS)) &&
           !hasAny(clause, TRUNK_WORDS) && !hasAny(clause, HAND_WORDS) && !hasAny(clause, FOOT_WORDS);
}

/// What `clause`, which names the side `side` alone, says that `digest` contradicts.
[[nodiscard]] std::optional<std::string>
sideProblem(const Clause& clause, std::size_t side, const MotionDigest& digest) {
    const std::size_t other = 1 - side;
    const std::string name(SIDE_NAMES[side]);
    const std::string otherName(SIDE_NAMES[other]);
    if (hasAny(clause, HAND_WORDS)) {
        const double higher = digest.m_highestHand[other] - digest.m_highestHand[side];
        const bool busier = digest.m_handTravel[other] > BUSIER_LIMB * digest.m_handTravel[side];
        const bool idle = digest.m_handTravel[side] < IDLE_LIMB * digest.m_handTravel[other] &&
                          digest.m_handTravel[other] >= CLAIMED_DISTANCE;
        const bool wrong = (busier && higher > HIGHER_HAND) || (idle && higher > -HIGHER_HAND);
        return wrong ? std::optional("it names the " + name + " hand, but the " + otherName + " one moves")
                     : std::nullopt;
    }
    if (hasAny(clause, FOOT_WORDS)) {
        const bool wrong = digest.m_footTravel[other] > BUSIER_LIMB * digest.m_footTravel[side];
        return wrong ? std::optional("it names the " + name + " leg, but the " + otherName + " one moves")
                     : std::nullopt;
    }
    if (hasAny(clause, TURN_WORDS) && !hasAny(clause, TRUNK_WORDS)) {
        const bool wrong = digest.m_turnedTo[side] < CLAIMED_TURN;
        return wrong ? std::optional("it turns " + name + ", but the body does not") : std::nullopt;
    }
    if (goesSomewhere(clause)) {
        const std::size_t way = static_cast<std::size_t>(Direction::LEFT);
        const double gone = digest.m_travelled[way + side];
        const bool sideways = gone >= CLAIMED_DISTANCE && gone > digest.m_travelled[way + other];
        const bool turned =
            digest.m_turnedTo[side] >= CLAIMED_TURN && digest.m_turnedTo[side] > digest.m_turnedTo[other];
        return sideways || turned ? std::nullopt : std::optional("it goes to the " + name + ", but the body does not");
    }
    return std::nullopt;
}

}  // namespace

std::string_view gaitName(Gait gait) noexcept {
    constexpr std::array<std::string_view, 4> NAMES = {"still", "walk", "fast walk", "run"};
    return NAMES[static_cast<std::size_t>(gait)];
}

std::string_view directionName(Direction direction) noexcept {
    constexpr std::array<std::string_view, 4> NAMES = {"forward", "backward", "left", "right"};
    return NAMES[static_cast<std::size_t>(direction)];
}

std::string_view postureName(Posture posture) noexcept {
    constexpr std::array<std::string_view, 7> NAMES = {
        "standing", "bent over", "crouching", "sitting", "kneeling", "lying face up", "lying face down"};
    return NAMES[static_cast<std::size_t>(posture)];
}

ToolResult<MotionDigest> clipDigest(const MotionClip& clip) {
    const std::size_t frames = frameCount(clip);
    if (frames == 0) {
        return Common::toolFailure<MotionDigest>(ToolErrorCode::INVALID_ARGUMENT, "the clip has no frames");
    }
    const std::optional<DigestBones> bones = findBones(clip.m_skeleton);
    if (!bones) {
        return Common::toolFailure<MotionDigest>(
            ToolErrorCode::INVALID_ARGUMENT, "the clip lacks a wrist, foot, toe, lower leg or neck bone");
    }
    const Track track = follow(clip);
    MotionDigest digest;
    digest.m_seconds = static_cast<double>(frames - 1) * clip.m_frameSeconds;
    readPath(track, digest);
    readFeet(track, digest);
    const double standing = clip.m_skeleton.m_rest[0].translation.y;
    digest.m_lowestHips = track.m_world.front()[0].translation.y / standing;
    for (const std::vector<RigidTransform>& world : track.m_world) {
        digest.m_lowestHips = std::min(digest.m_lowestHips, world[0].translation.y / standing);
        for (std::size_t side = 0; side < SIDE_NAMES.size(); ++side) {
            digest.m_highestHand[side] =
                std::max(digest.m_highestHand[side], world[bones->m_hands[side]].translation.y);
        }
    }
    for (std::size_t side = 0; side < SIDE_NAMES.size(); ++side) {
        digest.m_handTravel[side] = travelOf(track, bones->m_hands[side]);
        digest.m_footTravel[side] = travelOf(track, bones->m_feet[side]);
    }
    digest.m_startPosture = postureAt(clip, track, *bones, 0);
    digest.m_endPosture = postureAt(clip, track, *bones, frames - 1);
    digest.m_phases = findPhases(track);
    return ToolResult<MotionDigest>::success(std::move(digest));
}

std::vector<std::string> digestText(const MotionDigest& digest) {
    std::vector<std::string> text;
    for (const MotionPhase& phase : digest.m_phases) {
        const double frameSeconds = digest.m_seconds / static_cast<double>(digest.m_phases.back().m_last - 1);
        std::string line = "from " + number(static_cast<double>(phase.m_first) * frameSeconds, 1) + " s to " +
                           number(static_cast<double>(phase.m_last - 1) * frameSeconds, 1) +
                           " s: " + std::string(gaitName(phase.m_gait));
        if (phase.m_gait != Gait::STILL) {
            line += " " + std::string(directionName(phase.m_direction));
        }
        if (std::abs(phase.m_turn) >= CLAIMED_TURN) {
            line += ", turning " + number(std::abs(phase.m_turn), 0) + " degrees to the " +
                    std::string(SIDE_NAMES[phase.m_turn > 0.0 ? 0 : 1]);
        }
        text.push_back(std::move(line));
    }
    text.push_back(
        "mean speed " + number(digest.m_speed, 2) + " m/s, " + number(digest.m_stepsPerSecond, 1) + " steps a second");
    for (std::size_t side = 0; side < SIDE_NAMES.size(); ++side) {
        text.push_back(
            std::string(SIDE_NAMES[side]) + " hand up to " + number(digest.m_highestHand[side], 2) + " m, moving " +
            number(digest.m_handTravel[side], 1) + " m, foot moving " + number(digest.m_footTravel[side], 1) + " m");
    }
    text.push_back("hips down to " + number(digest.m_lowestHips * 100.0, 0) + "% of their height");
    if (digest.m_longestFlight >= LONG_FLIGHT) {
        text.push_back("both feet off the ground for " + number(digest.m_longestFlight, 2) + " s");
    }
    if (digest.m_footClearance > OFF_GROUND) {
        text.emplace_back("the feet never touch the ground");
    }
    text.push_back(
        "starts " + std::string(postureName(digest.m_startPosture)) + ", ends " +
        std::string(postureName(digest.m_endPosture)));
    return text;
}

std::vector<std::string> captionDisagreements(std::string_view caption, const MotionDigest& digest) {
    const auto hasGait = [&](Gait gait) {
        return std::ranges::find(digest.m_phases, gait, &MotionPhase::m_gait) != digest.m_phases.end();
    };
    const bool walks = hasGait(Gait::WALK) || hasGait(Gait::FAST_WALK);
    const bool runs = hasGait(Gait::RUN) || hasGait(Gait::FAST_WALK);
    const auto travelled = [&](Direction direction) {
        return digest.m_travelled[static_cast<std::size_t>(direction)] >= CLAIMED_DISTANCE;
    };
    std::vector<std::string> problems;
    for (const Clause& clause : findClauses(caption)) {
        const bool saysWalk = hasAny(clause, WALK_WORDS);
        const bool saysRun = hasAny(clause, RUN_WORDS);
        const bool inPlace = hasAny(clause, PLACE_WORDS);
        if (saysWalk && !saysRun && !inPlace && !walks) {
            problems.emplace_back(runs ? "it walks, but the body runs" : "it walks, but the body stays in place");
        }
        if (saysRun && !saysWalk && !inPlace && !runs) {
            problems.emplace_back(walks ? "it runs, but the body walks" : "it runs, but the body stays in place");
        }
        if (goesSomewhere(clause) && !inPlace) {
            if (hasAny(clause, FORWARD_WORDS) && !travelled(Direction::FORWARD)) {
                problems.emplace_back("it goes forwards, but the body does not");
            }
            if (hasAny(clause, BACKWARD_WORDS) && !travelled(Direction::BACKWARD)) {
                problems.emplace_back("it goes backwards, but the body does not");
            }
        }
        const bool left = hasWord(clause, SIDE_NAMES[0]);
        const bool right = hasWord(clause, SIDE_NAMES[1]);
        if (left != right) {
            if (std::optional<std::string> problem = sideProblem(clause, left ? 0 : 1, digest)) {
                problems.push_back(std::move(*problem));
            }
        }
    }
    return problems;
}

}  // namespace MakersDozen::Tools::Motion
