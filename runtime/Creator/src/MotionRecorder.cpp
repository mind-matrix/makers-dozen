#include "MakersDozen/Creator/MotionRecorder.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Easing.h"
#include "Junk/Core/Quat.h"
#include "MakersDozen/Export/CurveFit.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float FRAMES_PER_SECOND = 30.0f;
constexpr int STEPS_PER_FRAME = 2;
constexpr float STEP_SECONDS = 1.0f / (FRAMES_PER_SECOND * STEPS_PER_FRAME);
constexpr std::string_view STANDING_CLIP = "idle";
/// How many frames everything takes to swing as the clip makes it.
constexpr std::size_t SETTLES = 45;
constexpr std::size_t SHORT_LOOP = 60;
constexpr std::size_t SETTLES_IN_SHORT_LOOP = 90;
constexpr std::size_t MOST_OVERLAP = 15;
/// How many frames are played, and points bound, in one step.
constexpr std::size_t FRAMES_PER_STEP = 6;
constexpr std::size_t POINTS_PER_STEP = 1500;
/// To how many points a joint is fitted, how many of them a point of the mesh is close to, and how many moments all
/// clips together give for that.
constexpr std::size_t SAMPLES = 24;
constexpr std::size_t NEAREST = 4;
constexpr std::size_t MOMENTS = 36;
constexpr float OFFSET_STEP = 1.0e-4f;
/// How much of a gain, in metres, changes how a point follows its bones altogether.
constexpr float STIFFNESS = 0.002f;
/// How far a clip may be from what was recorded: as a share of a turn's quaternion, in metres, and as a share of size.
constexpr float TURN_TOLERANCE = 0.0007f;
constexpr float PLACE_TOLERANCE = 0.0006f;
constexpr float SIZE_TOLERANCE = 0.002f;
/// The share of the work that is recording.
constexpr float RECORDING = 0.6f;
/// Where the character looks, seen from between its feet, in metres.
constexpr float VIEWER_AHEAD = 4.0f;
/// How long the end of a joint without another one after it is, in metres.
constexpr float SHORT_END = 0.02f;
constexpr float SOFT_END = 0.03f;

std::int16_t stepsOf(float metres) {
    return static_cast<std::int16_t>(std::lround(std::clamp(metres / OFFSET_STEP, -32767.0f, 32767.0f)));
}

/// Where `influences` take a point that rests at `rest` when `moved(joint)` is how each joint moves.
template <typename Moved>
Vec3 carried(const Export::Influences& influences, const Vec3& rest, const Moved& moved) {
    Vec3 place;
    for (std::size_t slot = 0; slot < Export::MOST_INFLUENCES; ++slot) {
        if (influences.m_weights[slot] > 0.0f) {
            place = place + transformPoint(moved(influences.m_joints[slot]), rest) * influences.m_weights[slot];
        }
    }
    return place;
}

Transform between(const Transform& from, const Transform& to, float share) {
    const auto blend = [&](float a, float b) { return a + (b - a) * share; };
    const Quat& a = from.rotation;
    const float side =
        a.x * to.rotation.x + a.y * to.rotation.y + a.z * to.rotation.z + a.w * to.rotation.w < 0.0f ? -1.0f : 1.0f;
    return {
        .translation = from.translation + (to.translation - from.translation) * share,
        .rotation = normalize(Quat{
            blend(a.x, to.rotation.x * side),
            blend(a.y, to.rotation.y * side),
            blend(a.z, to.rotation.z * side),
            blend(a.w, to.rotation.w * side)}),
        .scale = from.scale + (to.scale - from.scale) * share};
}

/// Whether `curve` never leaves `usual` by more than `tolerance`.
bool isAlways(const Export::Curve& curve, std::span<const float> usual, float tolerance) {
    return curve.keys() == 1 && std::ranges::equal(curve.m_values, usual, [&](float value, float rests) {
               return std::abs(value - rests) <= tolerance;
           });
}

}  // namespace

MotionRecorder::MotionRecorder(
    const BodySpace& space,
    const MotionLibrary& library,
    const RecordedCharacter& character,
    const SoftMotion& soft,
    std::vector<MovingPart> parts) :
        m_space(space), m_library(library), m_character(character), m_soft(soft), m_parts(std::move(parts)) {
}

std::unique_ptr<MotionRecorder> MotionRecorder::create(
    const BodySpace& space,
    const MotionLibrary& library,
    const RecordedCharacter& character,
    const SoftMotion& soft,
    std::vector<MovingPart> parts) {
    std::unique_ptr<MotionRecorder> recorder(new MotionRecorder(space, library, character, soft, std::move(parts)));
    recorder->m_animator = Animator::create(space, library);
    if (recorder->m_animator == nullptr) {
        return nullptr;
    }
    Animator& animator = *recorder->m_animator;
    animator.setBody(*character.m_body, character.m_soles, character.m_clothes);
    animator.setExpression(character.m_expression);
    animator.setViewer({0.0f, character.m_body->m_eyes[0].m_centre.y, VIEWER_AHEAD});
    recorder->m_standing = library.findClip(STANDING_CLIP).value_or(0);
    recorder->addSoftJoints();
    recorder->m_moments.m_joints = recorder->jointCount();
    recorder->m_momentsPerClip = std::max<std::size_t>(MOMENTS / recorder->clipCount(), 1);
    recorder->m_offsets.resize(recorder->m_parts.size());
    recorder->begin(recorder->clipAt(0));
    return recorder;
}

void MotionRecorder::addSoftJoints() {
    for (std::size_t part = 0; part < m_parts.size(); ++part) {
        const std::vector<Vec3>& rests = m_parts[part].m_mesh.m_points;
        for (const SoftGroup& group : m_parts[part].m_groups) {
            SoftJoint joint{.m_part = part, .m_group = group};
            const std::size_t count = std::min(group.m_points.size(), SAMPLES);
            for (std::size_t sample = 0; sample < count; ++sample) {
                const std::uint32_t point = group.m_points[sample * group.m_points.size() / count];
                joint.m_samples.push_back(point);
                joint.m_rests.push_back(rests[point]);
                joint.m_middle = joint.m_middle + rests[point] * (1.0f / static_cast<float>(count));
            }
            m_softJoints.push_back(std::move(joint));
        }
    }
    m_softMoved.resize(m_softJoints.size());
}

std::size_t MotionRecorder::jointCount() const noexcept {
    return m_space.jointCount() + m_softJoints.size();
}

std::size_t MotionRecorder::clipCount() const noexcept {
    return m_character.m_clips.empty() ? m_library.clipCount() : m_character.m_clips.size();
}

std::size_t MotionRecorder::clipAt(std::size_t place) const {
    return m_character.m_clips.empty() ? place : m_character.m_clips[place];
}

void MotionRecorder::begin(std::size_t clip) {
    const bool loops = m_library.loops(clip);
    const auto frames =
        std::max<std::size_t>(static_cast<std::size_t>(std::lround(m_library.duration(clip) * FRAMES_PER_SECOND)), 2);
    m_take = {
        .m_clip = clip,
        .m_loops = loops,
        .m_settles = loops && frames < SHORT_LOOP ? SETTLES_IN_SHORT_LOOP : SETTLES,
        .m_frames = frames,
        .m_overlaps = loops ? std::min(MOST_OVERLAP, frames / 3) : 1};
    m_animator->play(loops ? clip : m_standing, true);
}

void MotionRecorder::playFrame() {
    if (!m_take.m_loops && m_take.m_played == m_take.m_settles) {
        m_animator->play(m_take.m_clip, false);
    }
    for (int step = 0; step < STEPS_PER_FRAME; ++step) {
        m_animator->advance(STEP_SECONDS);
        m_soft.advance(*m_animator, STEP_SECONDS);
    }
    ++m_take.m_played;
    for (const MovingPart& part : m_parts) {
        if (part.m_motion != nullptr) {
            part.m_motion->follow(m_soft);
        }
    }
    std::vector<Vec3> places;
    for (std::size_t index = 0; index < m_softJoints.size(); ++index) {
        const SoftJoint& joint = m_softJoints[index];
        places.clear();
        for (const std::uint32_t point : joint.m_samples) {
            places.push_back(m_parts[joint.m_part].m_motion->place(point));
        }
        m_softMoved[index] = Export::fitMovement(
            joint.m_rests,
            places,
            m_soft.moved()[joint.m_group.m_parent].rotation,
            joint.m_group.m_kind == Export::JointKind::MUSCLE);
    }
}

void MotionRecorder::keepFrame() {
    const std::span<const Transform> locals = m_animator->locals();
    const std::span<const Transform> globals = m_animator->globals();
    m_take.m_locals.insert(m_take.m_locals.end(), locals.begin(), locals.end());
    for (std::size_t index = 0; index < m_softJoints.size(); ++index) {
        const Transform& parent = globals[m_softJoints[index].m_group.m_parent];
        const Quat back = conjugate(parent.rotation);
        const Vec3 place = transformPoint(m_softMoved[index], m_softJoints[index].m_middle);
        m_take.m_locals.push_back(
            {.translation = rotate(back, place - parent.translation),
             .rotation = normalize(back * m_softMoved[index].rotation),
             .scale = m_softMoved[index].scale});
    }
    m_take.m_speed += m_animator->speed() / static_cast<float>(m_take.m_frames + m_take.m_overlaps);
}

void MotionRecorder::keepMoment() {
    const std::span<const Transform> moved = m_soft.moved();
    m_moments.m_moved.insert(m_moments.m_moved.end(), moved.begin(), moved.end());
    m_moments.m_moved.insert(m_moments.m_moved.end(), m_softMoved.begin(), m_softMoved.end());
    for (std::size_t part = 0; part < m_parts.size(); ++part) {
        if (m_parts[part].m_motion == nullptr) {
            continue;
        }
        const Export::Mesh& mesh = m_parts[part].m_mesh;
        for (std::size_t point = 0; point < mesh.m_points.size(); ++point) {
            const Vec3 usual = carried(
                mesh.m_influences[point], mesh.m_points[point], [&](std::size_t joint) { return moved[joint]; });
            const Vec3 off = m_parts[part].m_motion->place(point) - usual;
            m_offsets[part].push_back({stepsOf(off.x), stepsOf(off.y), stepsOf(off.z)});
        }
    }
}

Export::Track MotionRecorder::trackOf(std::size_t joint, std::span<const Transform> frames) const {
    const std::size_t count = jointCount();
    std::vector<float> turns;
    std::vector<float> places;
    std::vector<float> sizes;
    Quat before = Quat::identity();
    for (std::size_t at = joint; at < frames.size(); at += count) {
        const Quat turn = frames[at].rotation;
        const bool isOpposite = turn.x * before.x + turn.y * before.y + turn.z * before.z + turn.w * before.w < 0.0f;
        before = isOpposite ? Quat{-turn.x, -turn.y, -turn.z, -turn.w} : turn;
        turns.insert(turns.end(), {before.x, before.y, before.z, before.w});
        const Vec3& place = frames[at].translation;
        places.insert(places.end(), {place.x, place.y, place.z});
        sizes.push_back(frames[at].scale.x);
    }
    const auto fitted = [&](std::span<const float> values, std::size_t dimensions, float tolerance) {
        return Export::fitCurve(
            {.m_values = values,
             .m_dimensions = dimensions,
             .m_perSecond = FRAMES_PER_SECOND,
             .m_loops = m_take.m_loops},
            tolerance);
    };
    Export::Track track{
        .m_joint = joint,
        .m_turn = fitted(turns, 4, TURN_TOLERANCE),
        .m_place = fitted(places, 3, PLACE_TOLERANCE),
        .m_size = fitted(sizes, 1, SIZE_TOLERANCE)};
    const std::size_t bones = m_space.jointCount();
    const std::size_t parent = joint < bones ? static_cast<std::size_t>(std::max<int>(m_space.jointParents()[joint], 0))
                                             : m_softJoints[joint - bones].m_group.m_parent;
    const Vec3 rest = joint < bones ? m_character.m_body->m_joints[joint] : m_softJoints[joint - bones].m_middle;
    const Vec3 usual = joint == 0 ? rest : rest - m_character.m_body->m_joints[parent];
    if (isAlways(track.m_turn, std::array{0.0f, 0.0f, 0.0f, 1.0f}, TURN_TOLERANCE)) {
        track.m_turn = {};
    }
    if (isAlways(track.m_place, std::array{usual.x, usual.y, usual.z}, PLACE_TOLERANCE)) {
        track.m_place = {};
    }
    if (isAlways(track.m_size, std::array{1.0f}, SIZE_TOLERANCE)) {
        track.m_size = {};
    }
    return track;
}

void MotionRecorder::cut() {
    const std::size_t count = jointCount();
    const std::size_t frames = m_take.m_frames;
    std::vector<Transform> kept(count * (frames + 1));
    const std::size_t phase = (m_take.m_settles + 1) % frames;
    for (std::size_t frame = 0; frame < frames + 1; ++frame) {
        const std::size_t from = m_take.m_loops ? (frame + frames - phase) % frames : frame;
        const float share = m_take.m_loops && from < m_take.m_overlaps
                                ? smoothstep(0.0f, static_cast<float>(m_take.m_overlaps), static_cast<float>(from))
                                : 1.0f;
        for (std::size_t joint = 0; joint < count; ++joint) {
            const Transform& own = m_take.m_locals[from * count + joint];
            kept[frame * count + joint] =
                share < 1.0f ? between(m_take.m_locals[(from + frames) * count + joint], own, share) : own;
        }
    }
    Export::Clip clip{
        .m_name = std::string(m_library.clipName(m_take.m_clip)),
        .m_seconds = static_cast<float>(frames) / FRAMES_PER_SECOND,
        .m_loops = m_take.m_loops,
        .m_speed = m_take.m_loops ? m_take.m_speed : 0.0f};
    for (std::size_t joint = 0; joint < count; ++joint) {
        Export::Track track = trackOf(joint, kept);
        if (track.m_turn.keys() + track.m_place.keys() + track.m_size.keys() > 0) {
            clip.m_tracks.push_back(std::move(track));
        }
    }
    m_clips.push_back(std::move(clip));
}

std::vector<std::uint16_t> MotionRecorder::candidates(std::size_t part, std::uint32_t point) const {
    const Export::Mesh& mesh = m_parts[part].m_mesh;
    std::vector<std::uint16_t> chosen;
    for (std::size_t slot = 0; slot < Export::MOST_INFLUENCES; ++slot) {
        if (mesh.m_influences[point].m_weights[slot] > 0.0f) {
            chosen.push_back(mesh.m_influences[point].m_joints[slot]);
        }
    }
    std::vector<std::size_t> touched = m_parts[part].m_wornOver;
    std::ranges::copy(m_parts[part].m_wornUnder, std::back_inserter(touched));
    std::vector<std::pair<float, std::uint16_t>> near;
    for (std::size_t index = 0; index < m_softJoints.size(); ++index) {
        const std::size_t owner = m_softJoints[index].m_part;
        if (owner != part && std::ranges::find(touched, owner) == touched.end()) {
            continue;
        }
        float least = std::numeric_limits<float>::max();
        for (const Vec3& rest : m_softJoints[index].m_rests) {
            const Vec3 off = rest - mesh.m_points[point];
            least = std::min(least, dot(off, off));
        }
        near.emplace_back(least, static_cast<std::uint16_t>(m_space.jointCount() + index));
    }
    const std::size_t count = std::min(near.size(), touched.empty() ? NEAREST : 2 * NEAREST);
    std::ranges::partial_sort(near, near.begin() + static_cast<std::ptrdiff_t>(count));
    for (std::size_t place = 0; place < count; ++place) {
        chosen.push_back(near[place].second);
    }
    return chosen;
}

Export::Influences MotionRecorder::bound(std::size_t part, std::uint32_t point) const {
    const Export::Mesh& mesh = m_parts[part].m_mesh;
    const Export::Influences& usual = mesh.m_influences[point];
    const std::size_t size = mesh.m_points.size();
    std::vector<Vec3> goals;
    bool isMoved = false;
    for (std::size_t moment = 0; moment < m_moments.count(); ++moment) {
        const Offset& off = m_offsets[part][moment * size + point];
        isMoved = isMoved || std::ranges::any_of(off, [](std::int16_t steps) { return std::abs(steps) > 2; });
        goals.push_back(
            Export::carried(usual, mesh.m_points[point], m_moments, moment) +
            Vec3{static_cast<float>(off[0]), static_cast<float>(off[1]), static_cast<float>(off[2])} * OFFSET_STEP);
    }
    return isMoved ? Export::solveInfluences(
                         mesh.m_points[point], goals, candidates(part, point), m_moments, usual, STIFFNESS)
                   : usual;
}

void MotionRecorder::bind() {
    std::size_t left = POINTS_PER_STEP;
    while (left > 0 && m_boundPart < m_parts.size()) {
        MovingPart& part = m_parts[m_boundPart];
        if (part.m_motion == nullptr || m_boundPoint == part.m_mesh.m_points.size()) {
            m_offsets[m_boundPart] = {};
            m_boundPoint = 0;
            ++m_boundPart;
            continue;
        }
        part.m_mesh.m_influences[m_boundPoint] = bound(m_boundPart, static_cast<std::uint32_t>(m_boundPoint));
        ++m_boundPoint;
        --left;
    }
}

bool MotionRecorder::step() {
    if (m_isRecorded) {
        bind();
        return m_boundPart < m_parts.size();
    }
    for (std::size_t frame = 0; frame < FRAMES_PER_STEP; ++frame) {
        playFrame();
        if (m_take.m_played <= m_take.m_settles) {
            continue;
        }
        const std::size_t kept = m_take.m_played - m_take.m_settles - 1;
        keepFrame();
        const std::size_t apart = std::max<std::size_t>(m_take.m_frames / m_momentsPerClip, 1);
        if (kept % apart == apart / 2 && kept < apart * m_momentsPerClip) {
            keepMoment();
        }
        if (kept + 1 < m_take.m_frames + m_take.m_overlaps) {
            continue;
        }
        cut();
        m_isRecorded = m_clips.size() == clipCount();
        if (!m_isRecorded) {
            begin(clipAt(m_clips.size()));
        }
        break;
    }
    return true;
}

float MotionRecorder::progress() const noexcept {
    if (!m_isRecorded) {
        const auto whole = static_cast<float>(m_take.m_settles + m_take.m_frames + m_take.m_overlaps);
        const float clips = static_cast<float>(m_clips.size()) + static_cast<float>(m_take.m_played) / whole;
        return RECORDING * clips / static_cast<float>(clipCount());
    }
    std::size_t points = 0;
    std::size_t done = 0;
    for (std::size_t part = 0; part < m_parts.size(); ++part) {
        const std::size_t own = m_parts[part].m_motion == nullptr ? 0 : m_parts[part].m_mesh.m_points.size();
        points += own;
        done += part < m_boundPart ? own : (part == m_boundPart ? m_boundPoint : 0);
    }
    return RECORDING +
           (1.0f - RECORDING) * static_cast<float>(done) / static_cast<float>(std::max<std::size_t>(points, 1));
}

std::vector<Export::Joint> MotionRecorder::joints(float lift) const {
    const std::span<const std::int16_t> parents = m_space.jointParents();
    const std::vector<Vec3>& rests = m_character.m_body->m_joints;
    const std::size_t bones = m_space.flesh().first();
    std::vector<std::size_t> followers(rests.size(), 1);
    std::vector<std::size_t> next(rests.size(), 0);
    for (std::size_t joint = bones; joint-- > 1;) {
        const auto parent = static_cast<std::size_t>(parents[joint]);
        followers[parent] += followers[joint];
        if (next[parent] == 0 || followers[joint] >= followers[next[parent]]) {
            next[parent] = joint;
        }
    }
    const Vec3 up{0.0f, lift, 0.0f};
    std::vector<Export::Joint> joints;
    for (std::size_t joint = 0; joint < rests.size(); ++joint) {
        const bool isBone = joint < bones;
        const Vec3 from = parents[joint] < 0 ? rests[joint] - Vec3{0.0f, SHORT_END, 0.0f}
                                             : rests[static_cast<std::size_t>(parents[joint])];
        const Vec3 way = rests[joint] - from;
        const float size = std::max(length(way), 1.0e-4f);
        Vec3 end = rests[joint] + way * (std::max(size * 0.7f, SHORT_END) / size);
        if (isBone && next[joint] != 0 && length(rests[next[joint]] - rests[joint]) > SHORT_END * 0.25f) {
            end = rests[next[joint]];
        }
        if (joint == m_soft.joints().m_head) {
            end = {rests[joint].x, m_character.m_body->m_height, rests[joint].z};
        }
        joints.push_back(
            {.m_name = std::string(m_space.jointName(joint)),
             .m_parent = parents[joint] < 0 ? std::nullopt : std::optional(static_cast<std::size_t>(parents[joint])),
             .m_rest = rests[joint] + up,
             .m_end = end + up,
             .m_kind = isBone ? Export::JointKind::BONE : Export::JointKind::FLESH});
    }
    for (const SoftJoint& soft : m_softJoints) {
        joints.push_back(
            {.m_name = soft.m_group.m_name,
             .m_parent = soft.m_group.m_parent,
             .m_rest = soft.m_middle + up,
             .m_end = soft.m_middle + up + Vec3{0.0f, SOFT_END, 0.0f},
             .m_kind = soft.m_group.m_kind});
    }
    return joints;
}

RecordedMotion MotionRecorder::finish() {
    const Vec3 up{0.0f, -m_character.m_soles.ground(), 0.0f};
    RecordedMotion recorded{.m_joints = joints(up.y), .m_clips = std::move(m_clips), .m_moments = std::move(m_moments)};
    for (Export::Clip& clip : recorded.m_clips) {
        for (Export::Track& track : clip.m_tracks) {
            for (std::size_t height = 1; track.m_joint == 0 && height < track.m_place.m_values.size(); height += 3) {
                track.m_place.m_values[height] += up.y;
            }
        }
    }
    for (Transform& moved : recorded.m_moments.m_moved) {
        moved.translation = transformPoint(moved, up * -1.0f) + up;
    }
    for (MovingPart& part : m_parts) {
        for (Vec3& point : part.m_mesh.m_points) {
            point = point + up;
        }
        recorded.m_meshes.push_back(std::move(part.m_mesh));
    }
    m_parts.clear();
    return recorded;
}

}  // namespace MakersDozen::Creator
