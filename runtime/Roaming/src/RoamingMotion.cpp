#include "MakersDozen/Roaming/RoamingMotion.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Junk/Animation/MotionDatabase.h"
#include "Junk/Animation/PathWarp.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::Roaming {

namespace {

using Creator::ArrayFile;
using Creator::BodySpace;
using Creator::MotionRig;
using Junk::Animation::MotionDatabase;
using Junk::Animation::MotionFrame;
using Junk::Animation::MotionMirror;
using Junk::Animation::MotionRecording;
using Junk::Animation::MotionStretch;
using Junk::Animation::MotionTraits;
using Junk::Animation::Standing;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Roaming";
constexpr std::string_view FINGER = "finger";
constexpr std::size_t AXES = 3;
constexpr std::size_t FEET = 2;
constexpr std::size_t STRETCH_NUMBERS = 4;
constexpr std::size_t ACTION_FRAMES = 5;
constexpr std::size_t ACTION_SIZES = 4;
constexpr std::size_t HANDS = 2;
constexpr std::size_t HOLD_NUMBERS = 11;
/// How fast someone goes, in leg lengths a second, whose hands start to clench, and whose hands are clenched.
constexpr float STARTS_TO_CLENCH = 2.2f;
constexpr float CLENCHES = 3.4f;
/// Over how many frames someone stands still who does.
constexpr std::uint32_t STANDS_FOR = 15;
/// How fast somebody may sway who stands, in leg lengths a second.
constexpr float STANDS_UNDER = 0.1f;

constexpr std::array<std::pair<std::string_view, ActionKind>, static_cast<std::size_t>(ActionKind::COUNT)> KINDS{
    {{"leap", ActionKind::LEAP},
     {"leap and stop", ActionKind::LEAP_AND_STOP},
     {"hop", ActionKind::HOP},
     {"hop ahead", ActionKind::HOP_AHEAD},
     {"step over", ActionKind::STEP_OVER},
     {"roll", ActionKind::ROLL},
     {"slide", ActionKind::SLIDE},
     {"vault", ActionKind::VAULT},
     {"climb", ActionKind::CLIMB},
     {"rise from the front", ActionKind::RISE_FROM_FRONT},
     {"rise from the back", ActionKind::RISE_FROM_BACK}}};

/// The name of the like on the other side.
std::string otherSide(std::string_view name) {
    std::string other(name);
    if (name.ends_with(".L") || name.ends_with(".R")) {
        other.back() = name.back() == 'L' ? 'R' : 'L';
    }
    return other;
}

MotionMirror mirrorOf(const BodySpace& space, const MotionRig& rig) {
    MotionMirror mirror{
        .m_counterparts = std::vector<std::uint32_t>(rig.m_nodes.m_parents.size()), .m_amounts = rig.m_palms};
    std::vector<std::uint32_t>& others = mirror.m_counterparts;
    for (std::uint32_t node = 0; node < others.size(); ++node) {
        others[node] = node;
    }
    for (std::uint32_t joint = 0; joint < rig.m_joints; ++joint) {
        others[joint] = static_cast<std::uint32_t>(space.findJoint(otherSide(space.jointName(joint))).value_or(joint));
    }
    for (const std::array<std::uint32_t, FEET>& pair : {rig.m_ankles, rig.m_hands}) {
        others[pair[0]] = pair[1];
        others[pair[1]] = pair[0];
    }
    const std::span<const std::string> muscles = space.muscleNames();
    for (std::uint32_t muscle = 0; muscle < rig.m_muscleCount; ++muscle) {
        const auto other = std::ranges::find(muscles, otherSide(muscles[muscle]));
        if (other != muscles.end()) {
            others[rig.m_muscles + muscle] =
                rig.m_muscles + static_cast<std::uint32_t>(std::distance(muscles.begin(), other));
        }
    }
    return mirror;
}

std::vector<Vec3> placesOf(const ArrayFile& file, std::string_view name) {
    const auto numbers = file.array<std::int16_t>(name);
    const float scale = file.scale(name);
    std::vector<Vec3> places;
    places.reserve(numbers.size() / AXES);
    for (std::size_t at = 0; at + AXES <= numbers.size(); at += AXES) {
        const auto part = [&](std::size_t axis) { return static_cast<float>(numbers[at + axis]) * scale; };
        places.push_back({part(0), part(1), part(2)});
    }
    return places;
}

/// Whether nobody goes anywhere in `stretch`, with the `travel` of all frames.
bool staysPut(const MotionStretch& stretch, std::span<const Vec3> travel) {
    const auto isSlow = [](const Vec3& each) { return std::hypot(each.x, each.z) < STANDS_UNDER; };
    return std::ranges::all_of(travel.subspan(stretch.m_first, stretch.m_frames), isSlow);
}

/// The recording of `file`, or nothing when its arrays do not agree.
std::optional<MotionRecording> recordingOf(const ArrayFile& file, const MotionRig& rig) {
    MotionRecording recording;
    const auto rate = file.array<float>("rate");
    const auto groups = file.array<std::uint16_t>("turnGroups");
    const auto turns = file.array<std::int16_t>("turns");
    const auto efforts = file.array<std::uint8_t>("efforts");
    const auto stretches = file.array<std::uint32_t>("stretches");
    const std::vector<Vec3> pelvis = placesOf(file, "pelvis");
    const std::vector<Vec3> ankles = placesOf(file, "ankles");
    recording.m_travel = placesOf(file, "travel");
    if (rate.size() != 1 || pelvis.size() != recording.m_travel.size() || ankles.size() != pelvis.size() * FEET ||
        stretches.size() % STRETCH_NUMBERS != 0) {
        return std::nullopt;
    }
    recording.m_rate = rate.front();
    for (std::size_t at = 0; at + 1 < groups.size(); at += 2) {
        if (groups[at] >= recording.m_turning.size()) {
            recording.m_turning.resize(std::size_t{groups[at]} + 1);
        }
        recording.m_turning[groups[at]].push_back(groups[at + 1]);
    }
    recording.m_turns.assign(turns.begin(), turns.end());
    recording.m_moving = {0, rig.m_ankles[0], rig.m_ankles[1]};
    for (std::size_t frame = 0; frame < pelvis.size(); ++frame) {
        recording.m_places.insert(
            recording.m_places.end(), {pelvis[frame], ankles[frame * FEET], ankles[frame * FEET + 1]});
    }
    for (std::uint32_t muscle = 0; muscle < rig.m_muscleCount; ++muscle) {
        recording.m_working.push_back(rig.m_muscles + muscle);
    }
    recording.m_amounts.assign(efforts.begin(), efforts.end());
    for (std::size_t at = 0; at < stretches.size(); at += STRETCH_NUMBERS) {
        recording.m_stretches.push_back(
            {.m_first = stretches[at],
             .m_frames = stretches[at + 1],
             .m_tags = stretches[at + 2],
             .m_loops = stretches[at + 3] != 0});
        MotionStretch& stretch = recording.m_stretches.back();
        const bool isWithin = std::size_t{stretch.m_first} + stretch.m_frames <= recording.m_travel.size();
        if (stretch.m_loops && stretch.m_tags == static_cast<std::uint32_t>(MotionTag::GO) && isWithin &&
            staysPut(stretch, recording.m_travel)) {
            stretch.m_tags |= static_cast<std::uint32_t>(MotionTag::STAND);
        }
    }
    return recording;
}

ActionHold holdOf(std::span<const float> row) {
    return {
        .m_first = static_cast<std::uint32_t>(row[0]),
        .m_last = static_cast<std::uint32_t>(row[1]),
        .m_across = row[2],
        .m_beyond = row[3],
        .m_wrist = {.translation = {row[4], row[5], row[6]}, .rotation = {row[7], row[8], row[9], row[10]}}};
}

std::optional<std::vector<Action>> actionsOf(const ArrayFile& file, const MotionDatabase& database) {
    const std::vector<std::string> names = file.lines("actions");
    const auto frames = file.array<std::uint32_t>("actionFrames");
    const auto sizes = file.array<float>("actionSizes");
    const auto holds = file.array<float>("actionHolds");
    if (frames.size() != names.size() * ACTION_FRAMES || sizes.size() != names.size() * ACTION_SIZES ||
        holds.size() != names.size() * HANDS * HOLD_NUMBERS) {
        return std::nullopt;
    }
    std::vector<Action> actions;
    for (std::size_t index = 0; index < names.size(); ++index) {
        const auto kind = std::ranges::find(KINDS, names[index], &std::pair<std::string_view, ActionKind>::first);
        const std::span<const std::uint32_t> own = frames.subspan(index * ACTION_FRAMES, ACTION_FRAMES);
        if (kind == KINDS.end() || !std::ranges::is_sorted(own) || own.back() >= database.frameCount()) {
            return std::nullopt;
        }
        Action action{
            .m_kind = kind->second,
            .m_first = own[0],
            .m_leaves = own[1],
            .m_lands = own[2],
            .m_stands = own[3],
            .m_last = own[4],
            .m_soles = sizes[index * ACTION_SIZES],
            .m_front = sizes[index * ACTION_SIZES + 1],
            .m_room = sizes[index * ACTION_SIZES + 2],
            .m_height = sizes[index * ACTION_SIZES + 3],
            .m_holds = {
                holdOf(holds.subspan(index * HANDS * HOLD_NUMBERS, HOLD_NUMBERS)),
                holdOf(holds.subspan((index * HANDS + 1) * HOLD_NUMBERS, HOLD_NUMBERS))}};
        action.m_way.push_back({});
        for (std::uint32_t frame = action.m_first; frame < action.m_last; ++frame) {
            const Vec3 travel = database.travel({.m_frame = frame}) * (1.0f / database.rate());
            action.m_way.push_back(
                standingAt(action.m_way.back(), {.m_place = {travel.x, 0.0f, travel.z}, .m_heading = travel.y}));
        }
        actions.push_back(std::move(action));
    }
    return actions;
}

/// The frame around which the character moves the least of all that may be searched.
std::uint32_t stillestOf(const MotionDatabase& database) {
    std::uint32_t best = 0;
    float least = 1.0e9f;
    for (const auto& stretch : database.stretches()) {
        if ((stretch.m_tags & static_cast<std::uint32_t>(MotionTag::GO)) == 0) {
            continue;
        }
        float moved = 0.0f;
        for (std::uint32_t index = 0; index < stretch.m_frames; ++index) {
            const auto speedAt = [&](std::uint32_t at) {
                const Vec3 travel = database.travel({.m_frame = stretch.m_first + at});
                return std::hypot(travel.x, travel.z) + std::abs(travel.y);
            };
            moved += speedAt(index);
            if (index >= STANDS_FOR) {
                moved -= speedAt(index - STANDS_FOR);
                if (moved < least) {
                    least = moved;
                    best = stretch.m_first + index - STANDS_FOR / 2;
                }
            }
        }
    }
    return best;
}

}  // namespace

const Standing& Action::at(std::uint32_t frame) const {
    return m_way[std::clamp(frame, m_first, m_last) - m_first];
}

std::uint32_t Action::arrives() const noexcept {
    return m_kind == ActionKind::STEP_OVER ? m_stands : m_lands;
}

float Action::flight() const {
    return length(at(arrives()).m_place - at(m_leaves).m_place);
}

RoamingMotion::RoamingMotion(Carriage carriage) : m_carriage(std::move(carriage)) {
}

std::unique_ptr<RoamingMotion>
RoamingMotion::create(const ArrayFile& file, const BodySpace& space, const Creator::MotionLibrary& library) {
    const MotionRig& rig = library.rig();
    const std::optional<MotionRecording> recording = recordingOf(file, rig);
    const std::optional<std::size_t> walk = library.findClip("walk");
    const std::optional<std::size_t> run = library.findClip("run");
    std::optional<Carriage> carriage = Carriage::create(space);
    if (!recording.has_value() || !walk.has_value() || !run.has_value() || !carriage.has_value()) {
        JUNK_LOG_ERROR(TAG, "createRoamingMotionFailed: reason=", recording.has_value() ? "noClips" : "incomplete");
        return nullptr;
    }
    std::unique_ptr<RoamingMotion> motion(new RoamingMotion(*std::move(carriage)));
    const MotionTraits traits{.m_limbs = {rig.m_ankles[0], rig.m_ankles[1]}, .m_body = 0};
    motion->m_database = MotionDatabase::create(rig.m_nodes, *recording, traits, mirrorOf(space, rig));
    std::optional<std::vector<Action>> actions =
        motion->m_database == nullptr ? std::nullopt : actionsOf(file, *motion->m_database);
    motion->m_names = file.lines("names");
    if (!actions.has_value() || motion->m_names.size() != motion->m_database->stretches().size()) {
        JUNK_LOG_ERROR(TAG, "createRoamingMotionFailed: reason=arraysDisagree");
        return nullptr;
    }
    motion->m_actions = *std::move(actions);
    motion->m_ankles = rig.m_ankles;
    motion->m_standing = stillestOf(*motion->m_database);
    library.sample(*walk, 0.0f, true, motion->m_relaxed);
    library.sample(*run, 0.0f, true, motion->m_clenched);
    for (std::uint32_t joint = 0; joint < rig.m_joints; ++joint) {
        if (space.jointName(joint).starts_with(FINGER)) {
            motion->m_fingers.push_back(joint);
        }
    }
    return motion;
}

const std::shared_ptr<const MotionDatabase>& RoamingMotion::database() const noexcept {
    return m_database;
}

std::span<const Action> RoamingMotion::actions() const noexcept {
    return m_actions;
}

std::string_view RoamingMotion::nameOf(std::uint32_t frame) const noexcept {
    const Junk::Animation::MotionStretch& stretch = m_database->stretchOf(frame);
    return m_names[static_cast<std::size_t>(&stretch - m_database->stretches().data())];
}

std::uint32_t RoamingMotion::standingFrame() const noexcept {
    return m_standing;
}

bool RoamingMotion::canStand() const noexcept {
    const auto isStand = [](const MotionStretch& stretch) {
        return (stretch.m_tags & static_cast<std::uint32_t>(MotionTag::STAND)) != 0;
    };
    return std::ranges::any_of(m_database->stretches(), isStand);
}

const std::array<std::uint32_t, 2>& RoamingMotion::ankles() const noexcept {
    return m_ankles;
}

const Carriage& RoamingMotion::carriage() const noexcept {
    return m_carriage;
}

void RoamingMotion::holdFingers(float speed, std::span<Transform> pose) const {
    const float share = std::clamp((speed - STARTS_TO_CLENCH) / (CLENCHES - STARTS_TO_CLENCH), 0.0f, 1.0f);
    for (const std::uint32_t joint : m_fingers) {
        pose[joint].rotation = slerp(m_relaxed[joint].rotation, m_clenched[joint].rotation, share);
    }
}

}  // namespace MakersDozen::Roaming
