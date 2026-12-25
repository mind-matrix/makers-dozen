#include "MakersDozen/Creator/Motion.h"

#include <algorithm>
#include <cmath>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr float TURN_SCALE = 1.0f / 32767.0f;
constexpr std::size_t FEWEST_FRAMES = 4;
constexpr float SEAM_FRAMES = 5.0f;

std::vector<Vec3> vectorsOf(std::span<const float> values) {
    std::vector<Vec3> vectors;
    for (std::size_t at = 0; at + 3 <= values.size(); at += 3) {
        vectors.push_back(Vec3{values[at], values[at + 1], values[at + 2]});
    }
    return vectors;
}

Vec3 mix(const Vec3& a, const Vec3& b, float t) {
    return a + (b - a) * t;
}

Quat mix(const Quat& a, const Quat& b, float t) {
    const float sign = dot(a, b) < 0.0f ? -1.0f : 1.0f;
    const auto part = [&](float x, float y) { return x + (y * sign - x) * t; };
    return normalize(Quat{part(a.x, b.x), part(a.y, b.y), part(a.z, b.z), part(a.w, b.w)});
}

}  // namespace

std::unique_ptr<MotionLibrary> MotionLibrary::create(const ArrayFile& file, std::size_t jointCount) {
    std::unique_ptr<MotionLibrary> library(new MotionLibrary());
    const auto joints = file.array<std::uint16_t>("joints");
    const auto rate = file.array<float>("rate");
    library->m_joints.assign(joints.begin(), joints.end());
    if (joints.empty() || rate.size() != 1 || rate[0] <= 0.0f ||
        !std::ranges::all_of(joints, [&](std::uint16_t joint) { return joint < jointCount; })) {
        JUNK_LOG_ERROR(TAG, "createMotionFailed: reason=joints");
        return nullptr;
    }
    library->m_limits = JointLimits::create(file, jointCount);
    if (library->m_limits == nullptr) {
        return nullptr;
    }
    library->m_rate = rate[0];
    const auto loops = file.array<std::uint8_t>("loops");
    if (loops.size() != file.lines("clips").size()) {
        JUNK_LOG_ERROR(TAG, "createMotionFailed: reason=loops");
        return nullptr;
    }
    for (const std::string& name : file.lines("clips")) {
        const auto turns = file.array<std::int16_t>(name + "Turns");
        Clip clip{
            .m_name = name,
            .m_frames = turns.size() / (joints.size() * 4),
            .m_turns = {},
            .m_pelvis = vectorsOf(file.array<float>(name + "Pelvis")),
            .m_ankles = vectorsOf(file.array<float>(name + "Ankles")),
            .m_palms = {},
            .m_efforts = {},
            .m_speed = 0.0f,
            .m_loops = loops[library->m_clips.size()] != 0};
        const auto efforts = file.array<std::uint8_t>(name + "Efforts");
        clip.m_efforts.assign(efforts.begin(), efforts.end());
        const auto speed = file.array<float>(name + "Speed");
        if (file.has(name + "Palms")) {
            const auto palms = file.array<float>(name + "Palms");
            clip.m_palms.assign(palms.begin(), palms.end());
        }
        if (clip.m_frames < FEWEST_FRAMES || clip.m_pelvis.size() != clip.m_frames ||
            clip.m_ankles.size() != clip.m_frames * 2 || speed.size() != 1 || efforts.empty() ||
            efforts.size() % clip.m_frames != 0 ||
            (!clip.m_palms.empty() && clip.m_palms.size() != clip.m_frames * 2)) {
            JUNK_LOG_ERROR(TAG, "createMotionFailed: reason=arraysDisagree, clip=", std::string_view(name));
            return nullptr;
        }
        clip.m_speed = speed[0];
        for (std::size_t at = 0; at + 4 <= turns.size(); at += 4) {
            clip.m_turns.push_back(normalize(Quat{
                static_cast<float>(turns[at]) * TURN_SCALE,
                static_cast<float>(turns[at + 1]) * TURN_SCALE,
                static_cast<float>(turns[at + 2]) * TURN_SCALE,
                static_cast<float>(turns[at + 3]) * TURN_SCALE}));
        }
        library->m_clips.push_back(std::move(clip));
    }
    if (library->m_clips.empty()) {
        JUNK_LOG_ERROR(TAG, "createMotionFailed: reason=noClips");
        return nullptr;
    }
    return library;
}

std::size_t MotionLibrary::clipCount() const noexcept {
    return m_clips.size();
}

std::string_view MotionLibrary::clipName(std::size_t clip) const {
    return m_clips[clip].m_name;
}

std::optional<std::size_t> MotionLibrary::findClip(std::string_view name) const {
    const auto found = std::ranges::find(m_clips, name, &Clip::m_name);
    if (found == m_clips.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::distance(m_clips.begin(), found));
}

bool MotionLibrary::loops(std::size_t clip) const {
    return m_clips[clip].m_loops;
}

float MotionLibrary::duration(std::size_t clip) const {
    return static_cast<float>(m_clips[clip].m_frames - 1) / m_rate;
}

std::span<const std::uint16_t> MotionLibrary::joints() const noexcept {
    return m_joints;
}

const JointLimits& MotionLibrary::limits() const noexcept {
    return *m_limits;
}

void MotionLibrary::sample(std::size_t clip, float seconds, bool loops, MotionSample& out) const {
    const Clip& source = m_clips[clip];
    const std::size_t driven = m_joints.size();
    const float last = static_cast<float>(source.m_frames - 1);
    float place = seconds * m_rate;
    place = loops ? place - std::floor(place / last) * last : std::clamp(place, 0.0f, last);
    const std::size_t first = std::min(static_cast<std::size_t>(place), source.m_frames - 2);
    const float share = place - static_cast<float>(first);
    out.m_turns.resize(driven);
    for (std::size_t joint = 0; joint < driven; ++joint) {
        out.m_turns[joint] =
            mix(source.m_turns[first * driven + joint], source.m_turns[(first + 1) * driven + joint], share);
    }
    out.m_pelvis = mix(source.m_pelvis[first], source.m_pelvis[first + 1], share);
    for (std::size_t side = 0; side < out.m_ankles.size(); ++side) {
        out.m_ankles[side] = mix(source.m_ankles[first * 2 + side], source.m_ankles[(first + 1) * 2 + side], share);
    }
    out.m_speed = source.m_speed;
    const std::size_t muscles = source.m_efforts.size() / source.m_frames;
    out.m_efforts.resize(muscles);
    for (std::size_t muscle = 0; muscle < muscles; ++muscle) {
        const float before = source.m_efforts[first * muscles + muscle];
        const float after = source.m_efforts[(first + 1) * muscles + muscle];
        out.m_efforts[muscle] = std::lerp(before, after, share) / 255.0f;
    }
    out.m_palmGap = 0.0f;
    out.m_palmHold = 0.0f;
    if (!source.m_palms.empty()) {
        out.m_palmGap = std::lerp(source.m_palms[first * 2], source.m_palms[first * 2 + 2], share);
        out.m_palmHold = std::lerp(source.m_palms[first * 2 + 1], source.m_palms[first * 2 + 3], share);
    }
    const float left = last - place;
    if (loops && left < SEAM_FRAMES) {
        const float closeness = 1.0f - left / SEAM_FRAMES;
        const float ease = closeness * closeness * (3.0f - 2.0f * closeness);
        const std::size_t end = source.m_frames - 1;
        for (std::size_t joint = 0; joint < driven; ++joint) {
            const Quat gap = source.m_turns[joint] * conjugate(source.m_turns[end * driven + joint]);
            out.m_turns[joint] = normalize(mix(Quat::identity(), gap, ease) * out.m_turns[joint]);
        }
        out.m_pelvis = out.m_pelvis + (source.m_pelvis[0] - source.m_pelvis[end]) * ease;
        for (std::size_t side = 0; side < out.m_ankles.size(); ++side) {
            out.m_ankles[side] = out.m_ankles[side] + (source.m_ankles[side] - source.m_ankles[end * 2 + side]) * ease;
        }
    }
}

void blend(MotionSample& from, const MotionSample& to, float share) {
    for (std::size_t joint = 0; joint < from.m_turns.size(); ++joint) {
        from.m_turns[joint] = mix(from.m_turns[joint], to.m_turns[joint], share);
    }
    from.m_pelvis = mix(from.m_pelvis, to.m_pelvis, share);
    for (std::size_t side = 0; side < from.m_ankles.size(); ++side) {
        from.m_ankles[side] = mix(from.m_ankles[side], to.m_ankles[side], share);
    }
    from.m_palmGap = from.m_palmHold > to.m_palmHold ? from.m_palmGap : to.m_palmGap;
    from.m_palmHold = std::lerp(from.m_palmHold, to.m_palmHold, share);
    from.m_speed = std::lerp(from.m_speed, to.m_speed, share);
    for (std::size_t muscle = 0; muscle < from.m_efforts.size(); ++muscle) {
        from.m_efforts[muscle] = std::lerp(from.m_efforts[muscle], to.m_efforts[muscle], share);
    }
}

}  // namespace MakersDozen::Creator
