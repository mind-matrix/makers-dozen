#include "MakersDozen/Tools/Motion/KeyReduction.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "MakersDozen/Tools/Motion/ClipExport.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Quatd;
using Common::RigidTransform;
using Common::Vec3d;

/// Quaternions closer than this are blended in a straight line.
constexpr double STRAIGHT_COSINE = 1.0 - 1e-9;

/// A limb's end, whose place is kept, and the foot points it stands on.
struct LimbEnd {
    std::string_view m_bone;
    std::array<bool, FOOT_POINT_COUNT> m_points{};
};

constexpr std::array<LimbEnd, 6> LIMB_ENDS = {
    LimbEnd{"wrist.L", {}},
    LimbEnd{"wrist.R", {}},
    LimbEnd{"foot.L", {true, false, false, false}},
    LimbEnd{"foot.R", {false, false, true, false}},
    LimbEnd{"toe2-1.L", {false, true, false, false}},
    LimbEnd{"toe2-1.R", {false, false, false, true}}};

[[nodiscard]] Quatd quaternionOf(const std::array<float, 4>& key) {
    const Quatd q{key[0], key[1], key[2], key[3]};
    const double size = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return {q.x / size, q.y / size, q.z / size, q.w / size};
}

[[nodiscard]] Vec3d vectorOf(const std::array<float, 3>& key) {
    return {key[0], key[1], key[2]};
}

[[nodiscard]] Quatd between(const Quatd& a, const Quatd& b, double weight) {
    double cosine = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    const double sign = cosine < 0.0 ? -1.0 : 1.0;
    cosine *= sign;
    double weightA = 1.0 - weight;
    double weightB = weight;
    if (cosine < STRAIGHT_COSINE) {
        const double angle = std::acos(cosine);
        weightA = std::sin(weightA * angle) / std::sin(angle);
        weightB = std::sin(weightB * angle) / std::sin(angle);
    }
    weightB *= sign;
    return {
        a.x * weightA + b.x * weightB,
        a.y * weightA + b.y * weightB,
        a.z * weightA + b.z * weightB,
        a.w * weightA + b.w * weightB};
}

[[nodiscard]] Vec3d between(const Vec3d& a, const Vec3d& b, double weight) {
    return a * (1.0 - weight) + b * weight;
}

[[nodiscard]] double apart(const Quatd& a, const Quatd& b) {
    const Quatd turn = Common::conjugate(a) * b;
    return 2.0 * std::atan2(std::sqrt(turn.x * turn.x + turn.y * turn.y + turn.z * turn.z), std::abs(turn.w));
}

[[nodiscard]] double apart(const Vec3d& a, const Vec3d& b) {
    return Common::length(a - b);
}

/// One value of a bone at every frame of the clip: as it is, and as the kept keys play it.
template <typename Value>
class Channel {
public:
    /// Keeps the first and last keys and those without which a frame would be further than `bound` from what it is.
    Channel(std::vector<Value> values, double bound) :
            m_whole(std::move(values)), m_reduced(m_whole), m_kept(m_whole.size(), false) {
        m_kept.front() = true;
        m_kept.back() = true;
        std::vector<std::pair<std::size_t, std::size_t>> open{{0, m_whole.size() - 1}};
        while (!open.empty()) {
            const auto [first, last] = open.back();
            open.pop_back();
            play(first, last);
            double worst = bound;
            std::optional<std::size_t> split;
            for (std::size_t frame = first + 1; frame < last; ++frame) {
                if (const double error = apart(m_whole[frame], m_reduced[frame]); error > worst) {
                    worst = error;
                    split = frame;
                }
            }
            if (split) {
                m_kept[*split] = true;
                m_reduced[*split] = m_whole[*split];
                open.emplace_back(first, *split);
                open.emplace_back(*split, last);
            }
        }
    }

    [[nodiscard]] const Value& whole(std::size_t frame) const {
        return m_whole[frame];
    }
    [[nodiscard]] const Value& reduced(std::size_t frame) const {
        return m_reduced[frame];
    }
    [[nodiscard]] const std::vector<bool>& kept() const {
        return m_kept;
    }

    void keep(std::size_t frame) {
        if (m_kept[frame]) {
            return;
        }
        m_kept[frame] = true;
        m_reduced[frame] = m_whole[frame];
        std::size_t before = frame - 1;
        while (!m_kept[before]) {
            --before;
        }
        std::size_t after = frame + 1;
        while (!m_kept[after]) {
            ++after;
        }
        play(before, frame);
        play(frame, after);
    }

private:
    /// Fills the frames between the kept keys `first` and `last` with what those two play.
    void play(std::size_t first, std::size_t last) {
        for (std::size_t frame = first + 1; frame < last; ++frame) {
            const double weight = static_cast<double>(frame - first) / static_cast<double>(last - first);
            m_reduced[frame] = between(m_whole[first], m_whole[last], weight);
        }
    }

    std::vector<Value> m_whole;
    std::vector<Value> m_reduced;
    std::vector<bool> m_kept;
};

/// The channels of one bone of the character; a bone the clip does not animate has none and keeps `m_still`.
struct Joint {
    std::optional<Channel<Quatd>> m_rotation;
    std::optional<Channel<Vec3d>> m_translation;
    RigidTransform m_still{};

    [[nodiscard]] RigidTransform at(std::size_t frame, bool wholeRotation, bool wholeTranslation) const {
        RigidTransform local = m_still;
        if (m_rotation) {
            local.rotation = Common::toMat3(wholeRotation ? m_rotation->whole(frame) : m_rotation->reduced(frame));
        }
        if (m_translation) {
            local.translation = wholeTranslation ? m_translation->whole(frame) : m_translation->reduced(frame);
        }
        return local;
    }
};

/// The bones from the root down to `bone`.
[[nodiscard]] std::vector<std::size_t> chainTo(const Character::Skeleton& character, std::size_t bone) {
    std::vector<std::size_t> chain;
    for (auto walk = static_cast<std::int32_t>(bone); walk >= 0;
         walk = character.m_parents[static_cast<std::size_t>(walk)]) {
        chain.push_back(static_cast<std::size_t>(walk));
    }
    std::ranges::reverse(chain);
    return chain;
}

enum class Play : std::uint8_t { WHOLE, REDUCED };

/// Where the end of `chain` is at `frame`; with `Play::REDUCED`, the rotation of the bone `exactRotation` and the
/// translation of `exactTranslation` are taken from the whole clip.
[[nodiscard]] Vec3d endOf(
    const std::vector<Joint>& joints,
    const std::vector<std::size_t>& chain,
    std::size_t frame,
    Play play,
    std::optional<std::size_t> exactRotation = std::nullopt,
    std::optional<std::size_t> exactTranslation = std::nullopt) {
    RigidTransform world;
    for (const std::size_t bone : chain) {
        const bool whole = play == Play::WHOLE;
        world = Common::compose(
            world, joints[bone].at(frame, whole || exactRotation == bone, whole || exactTranslation == bone));
    }
    return world.translation;
}

/// Keeps the key at `frame` of the channel of `chain` with which its end comes nearest to `wanted`.
void keepBest(
    std::vector<Joint>& joints,
    const std::vector<std::size_t>& chain,
    std::size_t frame,
    const Vec3d& wanted) {
    double nearest = std::numeric_limits<double>::infinity();
    std::size_t best = 0;
    bool bestIsRotation = true;
    for (const std::size_t bone : chain) {
        if (joints[bone].m_rotation && !joints[bone].m_rotation->kept()[frame]) {
            if (const double left = apart(endOf(joints, chain, frame, Play::REDUCED, bone), wanted); left < nearest) {
                nearest = left;
                best = bone;
                bestIsRotation = true;
            }
        }
        if (joints[bone].m_translation && !joints[bone].m_translation->kept()[frame]) {
            if (const double left = apart(endOf(joints, chain, frame, Play::REDUCED, std::nullopt, bone), wanted);
                left < nearest) {
                nearest = left;
                best = bone;
                bestIsRotation = false;
            }
        }
    }
    if (nearest == std::numeric_limits<double>::infinity()) {
        return;
    }
    if (bestIsRotation) {
        joints[best].m_rotation->keep(frame);
    } else {
        joints[best].m_translation->keep(frame);
    }
}

/// Keeps keys until the end of `chain` is within `bound` of its place at every frame; returns whether it was already.
bool holdEnd(std::vector<Joint>& joints, const std::vector<std::size_t>& chain, std::size_t frames, double bound) {
    std::vector<Vec3d> wanted;
    wanted.reserve(frames);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        wanted.push_back(endOf(joints, chain, frame, Play::WHOLE));
    }
    bool untouched = true;
    bool held = false;
    while (!held) {
        held = true;
        std::optional<std::size_t> worst;
        double most = bound;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const double error = apart(endOf(joints, chain, frame, Play::REDUCED), wanted[frame]);
            if (error > bound) {
                held = false;
                untouched = false;
                if (error > most) {
                    most = error;
                    worst = frame;
                }
            }
            if (worst && (error <= bound || frame + 1 == frames)) {
                keepBest(joints, chain, *worst, wanted[*worst]);
                worst.reset();
                most = bound;
            }
        }
    }
    return untouched;
}

/// Keeps the keys of `chain` where a contact at one of `points` starts or ends.
void keepContacts(
    std::vector<Joint>& joints,
    const std::vector<std::size_t>& chain,
    const FittedClip& clip,
    const std::array<bool, FOOT_POINT_COUNT>& points) {
    for (std::size_t frame = 1; frame < clip.m_contacts.size(); ++frame) {
        for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
            const bool before = clip.m_contacts[frame - 1][point];
            const bool now = clip.m_contacts[frame][point];
            if (!points[point] || before == now) {
                continue;
            }
            for (const std::size_t bone : chain) {
                if (joints[bone].m_rotation) {
                    joints[bone].m_rotation->keep(now ? frame : frame - 1);
                }
                if (joints[bone].m_translation) {
                    joints[bone].m_translation->keep(now ? frame : frame - 1);
                }
            }
        }
    }
}

template <typename Key>
void dropKeys(std::vector<float>& times, std::vector<Key>& keys, const std::vector<bool>& kept) {
    std::size_t next = 0;
    for (std::size_t frame = 0; frame < kept.size(); ++frame) {
        if (kept[frame]) {
            times[next] = times[frame];
            keys[next] = keys[frame];
            ++next;
        }
    }
    times.resize(next);
    keys.resize(next);
}

}  // namespace

Gltf::CharacterAnimation
reduceKeys(const FittedClip& clip, const Character::Skeleton& character, const KeyBounds& bounds) {
    Gltf::CharacterAnimation animation = toCharacterAnimation(clip);
    const std::size_t frames = frameCount(clip);
    if (frames < 3) {
        return animation;
    }
    std::vector<Joint> joints(clip.m_boneCount);
    for (std::size_t bone = 0; bone < joints.size(); ++bone) {
        joints[bone].m_still = clip.m_locals[bone];
    }
    for (const Gltf::BoneTrack& track : animation.m_tracks) {
        std::vector<Quatd> rotations;
        std::ranges::transform(track.m_rotations, std::back_inserter(rotations), quaternionOf);
        joints[track.m_bone].m_rotation.emplace(std::move(rotations), bounds.m_rotation);
        if (!track.m_translations.empty()) {
            std::vector<Vec3d> translations;
            std::ranges::transform(track.m_translations, std::back_inserter(translations), vectorOf);
            joints[track.m_bone].m_translation.emplace(std::move(translations), bounds.m_distance);
        }
    }
    std::vector<std::vector<std::size_t>> chains;
    for (const LimbEnd& end : LIMB_ENDS) {
        const auto bone = std::ranges::find(character.m_names, end.m_bone);
        if (bone != character.m_names.end()) {
            chains.push_back(chainTo(character, static_cast<std::size_t>(bone - character.m_names.begin())));
            keepContacts(joints, chains.back(), clip, end.m_points);
        }
    }
    bool held = false;
    while (!held) {
        held = true;
        for (const std::vector<std::size_t>& chain : chains) {
            held = holdEnd(joints, chain, frames, bounds.m_distance) && held;
        }
    }
    for (Gltf::BoneTrack& track : animation.m_tracks) {
        const Joint& joint = joints[track.m_bone];
        dropKeys(track.m_rotationTimes, track.m_rotations, joint.m_rotation->kept());
        if (joint.m_translation) {
            dropKeys(track.m_translationTimes, track.m_translations, joint.m_translation->kept());
        }
    }
    return animation;
}

}  // namespace MakersDozen::Tools::Motion
