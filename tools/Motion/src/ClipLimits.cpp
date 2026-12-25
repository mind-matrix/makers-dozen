#include "MakersDozen/Tools/Motion/ClipLimits.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::ToolResult;
using Common::Vec3d;

/// A joint further out than this, in radians, is turned back; anything nearer is rounding.
constexpr double SMALLEST_EXCESS = 1e-6;

constexpr std::array<std::string_view, 5> SPINE = {"spine05", "spine04", "spine03", "spine02", "spine01"};
constexpr std::array<std::string_view, 3> NECK = {"neck01", "neck02", "head"};

/// The joints of a clip skeleton that share what they may not do, as bone indices from the body outwards.
struct Neighbours {
    /// The joints that pass a turn on both ways.
    std::vector<std::vector<std::size_t>> m_chains;
    /// Pairs whose first passes its turn on to its second.
    std::vector<std::pair<std::size_t, std::size_t>> m_outwards;
    /// Pairs whose second passes its twist back to its first.
    std::vector<std::pair<std::size_t, std::size_t>> m_twists;
};

[[nodiscard]] Neighbours neighboursIn(const ClipSkeleton& skeleton, const ClipLimits& limits) {
    Neighbours neighbours;
    const auto limited = [&](const std::string& name) {
        const std::optional<std::size_t> bone = findBone(skeleton, name);
        return bone && limits[*bone] ? bone : std::nullopt;
    };
    const auto joined = [&](std::optional<std::size_t> above, std::optional<std::size_t> bone) {
        return above && bone && skeleton.m_parents[*bone] == static_cast<std::int32_t>(*above);
    };
    const auto addChain = [&](std::span<const std::string_view> names) {
        std::vector<std::size_t> chain;
        for (const std::string_view name : names) {
            const std::optional<std::size_t> bone = limited(std::string(name));
            if (bone && (chain.empty() || joined(chain.back(), bone))) {
                chain.push_back(*bone);
            }
        }
        neighbours.m_chains.push_back(std::move(chain));
    };
    addChain(SPINE);
    addChain(NECK);
    for (const std::string side : {".L", ".R"}) {
        const auto addPair = [&](const std::string& above, const std::string& below, auto& pairs) {
            const std::optional<std::size_t> first = limited(above + side);
            const std::optional<std::size_t> second = limited(below + side);
            if (joined(first, second)) {
                pairs.emplace_back(*first, *second);
            }
        };
        addPair("clavicle", "upperarm01", neighbours.m_outwards);
        addPair("lowerarm01", "wrist", neighbours.m_twists);
    }
    return neighbours;
}

/// The joints' turns of one frame, away from rest, and their way back inside the limits.
class FrameLimiter {
public:
    FrameLimiter(const ClipLimits& limits, std::vector<Mat3d>& turns) : m_limits(limits), m_turns(turns) {
    }

    void run(const Neighbours& neighbours) {
        for (const std::vector<std::size_t>& chain : neighbours.m_chains) {
            for (std::size_t index = 0; index + 1 < chain.size(); ++index) {
                passOutwards(chain[index], chain[index + 1]);
            }
            for (std::size_t index = chain.size(); index-- > 1;) {
                passInwards(chain[index - 1], chain[index]);
            }
        }
        for (const auto& [first, second] : neighbours.m_outwards) {
            passOutwards(first, second);
        }
        for (const auto& [first, second] : neighbours.m_twists) {
            passTwistInwards(first, second);
        }
        for (std::size_t bone = 0; bone < m_turns.size(); ++bone) {
            m_turns[bone] = limited(bone);
        }
    }

private:
    /// The turn of `bone` at the edge of its limit, or as it is when it is inside.
    [[nodiscard]] Mat3d limited(std::size_t bone) const {
        if (!m_limits[bone]) {
            return m_turns[bone];
        }
        const Vec3d ways = Character::jointWays(*m_limits[bone], m_turns[bone]);
        const Vec3d allowed = Character::withinLimit(*m_limits[bone], ways);
        return Common::length(allowed - ways) < SMALLEST_EXCESS ? m_turns[bone]
                                                                : Character::jointTurn(*m_limits[bone], allowed);
    }

    void passOutwards(std::size_t bone, std::size_t next) {
        const Mat3d kept = limited(bone);
        m_turns[next] = Common::transpose(kept) * m_turns[bone] * m_turns[next];
        m_turns[bone] = kept;
    }

    void passInwards(std::size_t above, std::size_t bone) {
        const Mat3d kept = limited(bone);
        m_turns[above] = m_turns[above] * m_turns[bone] * Common::transpose(kept);
        m_turns[bone] = kept;
    }

    void passTwistInwards(std::size_t above, std::size_t bone) {
        const Character::JointLimit& limit = *m_limits[bone];
        const Vec3d ways = Character::jointWays(limit, m_turns[bone]);
        const double excess = ways.y - Character::withinLimit(limit, ways).y;
        const Mat3d twist = axisAngle(Common::column(m_limits[above]->m_frame, 1), excess);
        m_turns[above] = m_turns[above] * twist;
        m_turns[bone] = Common::transpose(twist) * m_turns[bone];
    }

    const ClipLimits& m_limits;
    std::vector<Mat3d>& m_turns;
};

}  // namespace

ToolResult<ClipLimits> canonicalLimits(const Character::AnnyModel& model) {
    const ToolResult<Character::JointRanges> ranges = Character::JointRanges::builtIn();
    if (!ranges) {
        return ToolResult<ClipLimits>::failure(ranges.error());
    }
    const ToolResult<Character::Skeleton> body = annySkeleton(model, Character::Phenotype{});
    if (!body) {
        return ToolResult<ClipLimits>::failure(body.error());
    }
    const ToolResult<ClipSkeleton> canonical = canonicalSkeleton(model);
    if (!canonical) {
        return ToolResult<ClipLimits>::failure(canonical.error());
    }
    const std::vector<std::string>& names = canonical.value().m_names;
    const std::vector<std::string>& bodyNames = body.value().m_names;
    const auto bodyBone = [&](std::size_t bone) {
        return static_cast<std::size_t>(std::ranges::find(bodyNames, names[bone]) - bodyNames.begin());
    };
    ClipLimits limits(names.size());
    for (std::size_t bone = 1; bone < limits.size(); ++bone) {
        const auto parent = static_cast<std::size_t>(canonical.value().m_parents[bone]);
        limits[bone] = names[bone].starts_with("pelvis")
                           ? Character::JointLimit{}
                           : ranges.value().limitBetween(body.value(), bodyBone(parent), bodyBone(bone));
    }
    return ToolResult<ClipLimits>::success(std::move(limits));
}

std::vector<JointCorrection> limitJoints(MotionClip& clip, const ClipLimits& limits, const std::vector<bool>& fixed) {
    const std::vector<Common::RigidTransform> rest = clipRestWorldPose(clip.m_skeleton);
    const std::size_t bones = clip.m_skeleton.m_names.size();
    const Neighbours neighbours = neighboursIn(clip.m_skeleton, limits);
    const auto parentRest = [&](std::size_t bone) {
        return rest[static_cast<std::size_t>(clip.m_skeleton.m_parents[bone])].rotation;
    };
    std::vector<JointCorrection> corrections;
    for (const std::string& name : clip.m_skeleton.m_names) {
        corrections.push_back(JointCorrection{.m_bone = name});
    }
    std::vector<Mat3d> turns(bones);
    for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
        Mat3d* rotations = clip.m_rotations.data() + frame * bones;
        for (std::size_t bone = 1; bone < bones; ++bone) {
            turns[bone] = parentRest(bone) * rotations[bone] * Common::transpose(rest[bone].rotation);
        }
        std::vector<Mat3d> kept = turns;
        const bool isFixed = !fixed.empty() && fixed[frame];
        FrameLimiter(limits, kept).run(isFixed ? Neighbours{} : neighbours);
        for (std::size_t bone = 1; bone < bones; ++bone) {
            const double angle = rotationAngle(Common::transpose(turns[bone]) * kept[bone]);
            if (angle < SMALLEST_EXCESS) {
                continue;
            }
            JointCorrection& correction = corrections[bone];
            if (isFixed) {
                ++correction.m_kept;
                continue;
            }
            ++correction.m_frames;
            if (angle > correction.m_angle) {
                correction.m_angle = angle;
                correction.m_worstFrame = frame;
            }
            rotations[bone] = Common::transpose(parentRest(bone)) * kept[bone] * rest[bone].rotation;
        }
    }
    std::erase_if(corrections, [](const JointCorrection& c) { return c.m_frames == 0 && c.m_kept == 0; });
    return corrections;
}

}  // namespace MakersDozen::Tools::Motion
