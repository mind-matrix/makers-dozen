#include "MakersDozen/Creator/Motion.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <span>
#include <utility>

#include "Junk/Assets/JunkFormat.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec4.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Animation::AnimationChannel;
using Junk::Animation::AnimationClip;
using Junk::Animation::ClipEvent;
using Junk::Assets::AnimationPath;
using Junk::Assets::NO_INDEX;
using Junk::Core::Quat;
using Junk::Core::Vec4;

constexpr std::string_view TAG = "Creator";
constexpr float TURN_SCALE = 1.0f / 32767.0f;
constexpr float EFFORT_SCALE = 1.0f / 255.0f;
constexpr std::size_t FEWEST_FRAMES = 4;
constexpr std::size_t SEAM_FRAMES = 5;
constexpr char EVENT_SEPARATOR = '\t';
constexpr std::string_view PALMS_HANG_FROM = "spine01";
constexpr std::string_view FLESH_OF_THE_TRUNK = "spine03";

/// The joint whose layer decides how hard each muscle works, by how the names of both start.
constexpr std::array<std::pair<std::string_view, std::string_view>, 18> MUSCLE_JOINTS{
    {{"biceps", "upperarm01"},
     {"triceps", "upperarm01"},
     {"deltoid", "upperarm01"},
     {"brachioradialis", "lowerarm01"},
     {"extensors", "lowerarm01"},
     {"flexors", "lowerarm01"},
     {"chest", "clavicle"},
     {"back", "clavicle"},
     {"trapezius", "clavicle"},
     {"shoulderBlade", "clavicle"},
     {"abdomen", "spine03"},
     {"oblique", "spine03"},
     {"spine", "spine03"},
     {"neck", "neck01"},
     {"quadriceps", "upperleg01"},
     {"hamstrings", "upperleg01"},
     {"calf", "lowerleg01"},
     {"shin", "lowerleg01"}}};

/// The joint that the layers of the muscle `name` follow.
std::uint32_t jointOfMuscle(const BodySpace& space, std::string_view name) {
    const std::size_t dot = std::min(name.find('.'), name.size());
    const auto known =
        std::ranges::find(MUSCLE_JOINTS, name.substr(0, dot), &std::pair<std::string_view, std::string_view>::first);
    const std::string joint(known == MUSCLE_JOINTS.end() ? FLESH_OF_THE_TRUNK : known->second);
    const std::optional<std::size_t> sided = space.findJoint(joint + std::string(name.substr(dot)));
    return static_cast<std::uint32_t>(sided.has_value() ? *sided : space.findJoint(joint).value_or(0));
}

/// The keys of one clip of a file, a frame after another.
class ClipReader {
public:
    ClipReader(const ArrayFile& file, const std::string& name, float rate, bool loops) :
            m_file(file), m_name(name), m_rate(rate), m_loops(loops) {
    }

    /// The clip, or nothing when its arrays do not agree with each other or with `rig`.
    [[nodiscard]] std::optional<AnimationClip> read(const MotionRig& rig, std::span<const std::uint16_t> shared) {
        const auto own = m_file.has(m_name + "Joints") ? m_file.array<std::uint16_t>(m_name + "Joints") : shared;
        const auto turns = m_file.array<std::int16_t>(m_name + "Turns");
        if (own.empty() || turns.size() % (own.size() * 4) != 0) {
            return std::nullopt;
        }
        m_frames = turns.size() / (own.size() * 4);
        if (m_frames < FEWEST_FRAMES) {
            return std::nullopt;
        }
        m_clip = {.m_name = m_name, .m_duration = static_cast<float>(m_frames - 1) / m_rate};
        for (std::size_t frame = 0; frame < m_frames; ++frame) {
            m_times.push_back(static_cast<float>(frame) / m_rate);
        }
        for (std::size_t index = 0; index < own.size(); ++index) {
            addTurns(own[index], turns.subspan(index * 4), own.size() * 4);
        }
        const bool agrees = addPlaces("Pelvis", std::array{0U}, 3) && addPlaces("Ankles", rig.m_ankles, 3) &&
                            addPlaces("Palms", std::array{rig.m_palms}, 2) && addPlaces("Free", rig.m_hands, 1) &&
                            addSpeed(rig.m_travel) && addEfforts(rig) && addEvents();
        if (!agrees || !isValid(m_clip, nodeCount(rig.m_nodes))) {
            return std::nullopt;
        }
        return std::move(m_clip);
    }

private:
    void add(std::uint32_t node, AnimationPath path, std::vector<Vec4> values) {
        std::vector<float> times = values.size() == 1 ? std::vector<float>{0.0f} : m_times;
        m_clip.m_channels.push_back(
            {.m_node = node, .m_path = path, .m_times = std::move(times), .m_values = std::move(values)});
    }

    /// How much the frame gives way to the first one, so that a loop closes.
    [[nodiscard]] float closing(std::size_t frame) const {
        const std::size_t left = m_frames - 1 - frame;
        if (!m_loops || left >= SEAM_FRAMES) {
            return 0.0f;
        }
        const float closeness = 1.0f - static_cast<float>(left) / static_cast<float>(SEAM_FRAMES);
        return closeness * closeness * (3.0f - 2.0f * closeness);
    }

    void addTurns(std::uint32_t joint, std::span<const std::int16_t> from, std::size_t apart) {
        std::vector<Quat> turns;
        for (std::size_t at = 0; at < from.size(); at += apart) {
            const auto part = [&](std::size_t axis) { return static_cast<float>(from[at + axis]) * TURN_SCALE; };
            turns.push_back(normalize(Quat{part(0), part(1), part(2), part(3)}));
        }
        const Quat gap = turns.front() * conjugate(turns.back());
        std::vector<Vec4> values;
        for (std::size_t frame = 0; frame < turns.size(); ++frame) {
            const float share = closing(frame);
            const Quat turn =
                share > 0.0f ? normalize(slerp(Quat::identity(), gap, share) * turns[frame]) : turns[frame];
            values.push_back({turn.x, turn.y, turn.z, turn.w});
        }
        add(joint, AnimationPath::ROTATION, std::move(values));
    }

    /// Adds the array that `ending` names, whose every row holds `axes` numbers for each of `nodes`. Returns whether it
    /// is absent or complete.
    [[nodiscard]] bool addPlaces(std::string_view ending, std::span<const std::uint32_t> nodes, std::size_t axes) {
        const std::string name = m_name + std::string(ending);
        if (!m_file.has(name)) {
            return true;
        }
        const auto numbers = m_file.array<float>(name);
        const std::size_t row = nodes.size() * axes;
        if (numbers.size() != m_frames * row) {
            return false;
        }
        for (std::size_t index = 0; index < nodes.size(); ++index) {
            std::vector<Vec4> values(m_frames);
            const auto partOf = [&](std::size_t frame, std::size_t axis) {
                return axis < axes ? numbers[frame * row + index * axes + axis] : 0.0f;
            };
            for (std::size_t frame = 0; frame < m_frames; ++frame) {
                const auto closed = [&](std::size_t axis) {
                    return partOf(frame, axis) + (partOf(0, axis) - partOf(m_frames - 1, axis)) * closing(frame);
                };
                values[frame] = {closed(0), closed(1), closed(2), 0.0f};
            }
            add(nodes[index], AnimationPath::TRANSLATION, std::move(values));
        }
        return true;
    }

    [[nodiscard]] bool addSpeed(std::uint32_t node) {
        if (!m_file.has(m_name + "Speed")) {
            return true;
        }
        const auto speed = m_file.array<float>(m_name + "Speed");
        if (speed.size() != 1) {
            return false;
        }
        add(node, AnimationPath::TRANSLATION, {Vec4{0.0f, 0.0f, speed.front(), 0.0f}});
        return true;
    }

    [[nodiscard]] bool addEfforts(const MotionRig& rig) {
        if (!m_file.has(m_name + "Efforts")) {
            return true;
        }
        const auto efforts = m_file.array<std::uint8_t>(m_name + "Efforts");
        std::vector<std::uint16_t> muscles(rig.m_muscleCount);
        std::iota(muscles.begin(), muscles.end(), std::uint16_t{0});
        if (m_file.has(m_name + "Muscles")) {
            const auto own = m_file.array<std::uint16_t>(m_name + "Muscles");
            muscles.assign(own.begin(), own.end());
        }
        const auto isKnown = [&](std::uint16_t muscle) { return muscle < rig.m_muscleCount; };
        if (efforts.size() != m_frames * muscles.size() || !std::ranges::all_of(muscles, isKnown)) {
            return false;
        }
        for (std::size_t index = 0; index < muscles.size(); ++index) {
            std::vector<Vec4> values;
            for (std::size_t frame = 0; frame < m_frames; ++frame) {
                const auto effort = static_cast<float>(efforts[frame * muscles.size() + index]);
                values.push_back({effort * EFFORT_SCALE, 0.0f, 0.0f, 0.0f});
            }
            add(rig.m_muscles + muscles[index], AnimationPath::TRANSLATION, std::move(values));
        }
        return true;
    }

    [[nodiscard]] bool addEvents() {
        if (!m_file.has(m_name + "Events")) {
            return true;
        }
        const auto times = m_file.array<float>(m_name + "EventTimes");
        const std::vector<std::string> events = m_file.lines(m_name + "Events");
        if (times.size() != events.size()) {
            return false;
        }
        for (std::size_t index = 0; index < events.size(); ++index) {
            const std::string& event = events[index];
            const std::size_t end = std::min(event.find(EVENT_SEPARATOR), event.size());
            m_clip.m_events.push_back(
                {.m_name = event.substr(0, end),
                 .m_time = times[index],
                 .m_payload = end < event.size() ? event.substr(end + 1) : std::string()});
        }
        return true;
    }

    const ArrayFile& m_file;
    const std::string& m_name;
    float m_rate;
    bool m_loops;
    std::size_t m_frames = 0;
    std::vector<float> m_times;
    AnimationClip m_clip;
};

}  // namespace

MotionRig motionRigOf(const BodySpace& space) {
    MotionRig rig{.m_joints = static_cast<std::uint32_t>(space.jointCount())};
    std::vector<std::uint32_t>& parents = rig.m_nodes.m_parents;
    for (const std::int16_t parent : space.jointParents()) {
        parents.push_back(parent < 0 ? NO_INDEX : static_cast<std::uint32_t>(parent));
    }
    const auto hangFrom = [&](std::uint32_t joint) {
        parents.push_back(joint);
        return static_cast<std::uint32_t>(parents.size() - 1);
    };
    const auto jointOf = [&](std::string_view name) {
        return static_cast<std::uint32_t>(space.findJoint(name).value_or(0));
    };
    rig.m_ankles = {hangFrom(jointOf("upperleg01.L")), hangFrom(jointOf("upperleg01.R"))};
    rig.m_palms = hangFrom(jointOf(PALMS_HANG_FROM));
    rig.m_travel = hangFrom(0);
    rig.m_hands = {hangFrom(jointOf("upperarm01.L")), hangFrom(jointOf("upperarm01.R"))};
    rig.m_muscles = static_cast<std::uint32_t>(parents.size());
    rig.m_muscleCount = static_cast<std::uint32_t>(space.muscleNames().size());
    for (const std::string& name : space.muscleNames()) {
        hangFrom(jointOfMuscle(space, name));
    }
    return rig;
}

std::unique_ptr<MotionLibrary> MotionLibrary::create(const ArrayFile& file, const BodySpace& space) {
    std::unique_ptr<MotionLibrary> library(new MotionLibrary());
    library->m_rig = motionRigOf(space);
    for (std::size_t joint = 0; joint < space.jointCount(); ++joint) {
        library->m_jointNames.emplace_back(space.jointName(joint));
    }
    library->m_clips = std::make_shared<const std::vector<AnimationClip>>();
    library->m_limits = JointLimits::create(file, space.jointCount());
    return library->m_limits != nullptr && library->add(file) ? std::move(library) : nullptr;
}

bool MotionLibrary::add(const ArrayFile& file) {
    const auto joints = file.array<std::uint16_t>("joints");
    const auto rate = file.array<float>("rate");
    const auto loops = file.array<std::uint8_t>("loops");
    const std::vector<std::string> names = file.lines("clips");
    if (rate.size() != 1 || rate[0] <= 0.0f || names.empty() || loops.size() != names.size() ||
        !std::ranges::all_of(joints, [&](std::uint16_t joint) { return joint < m_rig.m_joints; })) {
        JUNK_LOG_ERROR(TAG, "addMotionFailed: reason=incomplete");
        return false;
    }
    auto clips = std::make_shared<std::vector<AnimationClip>>(*m_clips);
    for (std::size_t index = 0; index < names.size(); ++index) {
        const std::string_view name = names[index];
        if (std::ranges::find(*clips, name, &AnimationClip::m_name) != clips->end()) {
            JUNK_LOG_ERROR(TAG, "addMotionFailed: reason=nameTaken, clip=", name);
            return false;
        }
        std::optional<AnimationClip> clip =
            ClipReader(file, names[index], rate[0], loops[index] != 0).read(m_rig, joints);
        if (!clip.has_value()) {
            JUNK_LOG_ERROR(TAG, "addMotionFailed: reason=arraysDisagree, clip=", name);
            return false;
        }
        clips->push_back(*std::move(clip));
    }
    m_clips = std::move(clips);
    std::ranges::transform(loops, std::back_inserter(m_loops), [](std::uint8_t loop) { return loop != 0; });
    return true;
}

const MotionRig& MotionLibrary::rig() const noexcept {
    return m_rig;
}

const std::shared_ptr<const std::vector<AnimationClip>>& MotionLibrary::clips() const noexcept {
    return m_clips;
}

std::size_t MotionLibrary::clipCount() const noexcept {
    return m_clips->size();
}

std::string_view MotionLibrary::clipName(std::size_t clip) const {
    return (*m_clips)[clip].m_name;
}

std::optional<std::size_t> MotionLibrary::findClip(std::string_view name) const {
    const auto found = std::ranges::find(*m_clips, name, &AnimationClip::m_name);
    if (found == m_clips->end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::distance(m_clips->begin(), found));
}

bool MotionLibrary::loops(std::size_t clip) const {
    return m_loops[clip];
}

float MotionLibrary::duration(std::size_t clip) const {
    return (*m_clips)[clip].m_duration;
}

bool MotionLibrary::moves(std::size_t clip, std::uint32_t node) const {
    return std::ranges::find((*m_clips)[clip].m_channels, node, &AnimationChannel::m_node) !=
           (*m_clips)[clip].m_channels.end();
}

const JointLimits& MotionLibrary::limits() const noexcept {
    return *m_limits;
}

std::shared_ptr<const Junk::Animation::BoneMask> MotionLibrary::partFrom(std::string_view joint) const {
    const auto found = std::ranges::find(m_jointNames, joint);
    if (found == m_jointNames.end()) {
        return nullptr;
    }
    const auto node = static_cast<std::uint32_t>(std::distance(m_jointNames.begin(), found));
    return std::make_shared<const Junk::Animation::BoneMask>(makeBoneMask(m_rig.m_nodes, node));
}

void MotionLibrary::sample(std::size_t clip, float seconds, bool loops, Junk::Animation::Pose& out) const {
    const float length = duration(clip);
    const float time = loops ? seconds - std::floor(seconds / length) * length : std::clamp(seconds, 0.0f, length);
    out.assign(nodeCount(m_rig.m_nodes), Junk::Core::Transform{});
    sampleClip((*m_clips)[clip], time, out);
}

}  // namespace MakersDozen::Creator
