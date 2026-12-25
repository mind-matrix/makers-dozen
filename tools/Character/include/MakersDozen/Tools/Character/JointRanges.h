#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Character {

/// The `formatVersion` of the joint range table this build reads.
inline constexpr std::uint32_t JOINT_RANGES_FORMAT_VERSION = 1;

/// How far a joint of one body may turn away from its rest pose.
///
/// A turn is taken apart in the joint's own frame, whose columns point across the joint (the axis it bends about),
/// along the bone it carries and to the side: the bone first twists about itself, then swings by a bend and a lean to
/// the side. Vectors of ways hold the bend in `x`, the twist in `y` and the lean in `z`, in radians.
struct JointLimit {
    /// The joint's frame in the body's space at rest.
    Common::Mat3d m_frame{};
    Common::Vec3d m_least{};
    Common::Vec3d m_most{};
};

/// The ways of `turn`, the rotation of a bone relative to its parent measured from rest: with `P` and `B` the world
/// rotations of parent and bone away from their rest rotations, `transpose(P) * B`.
[[nodiscard]] Common::Vec3d jointWays(const JointLimit& limit, const Common::Mat3d& turn);

/// The turn whose ways are `ways`.
[[nodiscard]] Common::Mat3d jointTurn(const JointLimit& limit, const Common::Vec3d& ways);

/// `ways` brought back to the nearest ones inside `limit`.
[[nodiscard]] Common::Vec3d withinLimit(const JointLimit& limit, const Common::Vec3d& ways);

/// How far the joints of a person turn: a bend, a twist and a lean to the side for each joint of Anny's skeleton, for
/// a body that stands with its arms hanging and its limbs straight.
class JointRanges final {
public:
    /// Parses the text of a joint range table. Fails with `INVALID_DATA` naming the joint or field that is wrong.
    [[nodiscard]] static Common::ToolResult<JointRanges> parse(std::string_view text);

    /// The table the build carries, `data/motion/joint_ranges.json`.
    [[nodiscard]] static Common::ToolResult<JointRanges> builtIn();

    /// How far `bone` of `skeleton` may turn relative to its ancestor `above`: the ranges of every joint from below
    /// `above` down to `bone`, added up along the ways of `bone`'s own frame, less what the rest pose is already bent.
    /// A bone that only spreads the twist of the one above it adds its twist, both to that bone and to the next one
    /// down. `share` scales the ranges. `std::nullopt` when the table has no range for `bone` or the skeleton lacks a
    /// bone the frame is measured from.
    [[nodiscard]] std::optional<JointLimit>
    limitBetween(const Skeleton& skeleton, std::size_t above, std::size_t bone, double share = 1.0) const;

private:
    struct Range {
        std::array<double, 3> m_least{};
        std::array<double, 3> m_most{};
        std::string m_spreadsTwistOf;
    };

    JointRanges() = default;

    [[nodiscard]] std::optional<JointLimit> ownLimit(const Skeleton& skeleton, std::size_t bone, double share) const;

    std::map<std::string, Range, std::less<>> m_ranges;
};

}  // namespace MakersDozen::Tools::Character
