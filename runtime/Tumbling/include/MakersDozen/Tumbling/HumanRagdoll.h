#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Animation/Pose.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Character/RagdollDescription.h"
#include "MakersDozen/Creator/BodySpace.h"

namespace MakersDozen::Tumbling {

/// The parts a body falls apart into for physics, each before those that hang from it. The left side, which is at +X,
/// comes before the right one.
enum class BodyPart : std::uint8_t {
    PELVIS,
    BELLY,
    CHEST,
    HEAD,
    LEFT_UPPER_ARM,
    LEFT_FOREARM,
    LEFT_HAND,
    RIGHT_UPPER_ARM,
    RIGHT_FOREARM,
    RIGHT_HAND,
    LEFT_THIGH,
    LEFT_SHIN,
    LEFT_FOOT,
    RIGHT_THIGH,
    RIGHT_SHIN,
    RIGHT_FOOT,
    COUNT,
};

inline constexpr std::size_t PART_COUNT = static_cast<std::size_t>(BodyPart::COUNT);

/// How the parts of a body are turned in the world and where their joints to the parts they hang from are.
using PartPlaces = std::array<Junk::Core::Transform, PART_COUNT>;

/// The ragdoll of a character's body, and what its parts say about the character's joints.
class HumanRagdoll final {
public:
    /// Returns none when `space` lacks a joint that a part moves.
    [[nodiscard]] static std::optional<HumanRagdoll> create(const Creator::BodySpace& space);

    /// Shapes the parts as `body` is: what lies on the ground lies as high as the skin does, and what is thicker weighs
    /// more.
    void setBody(const Creator::BodyShape& body);

    /// One node for each part, with the pose and the bodies at rest.
    [[nodiscard]] const Junk::Animation::Rig& rig() const noexcept;
    [[nodiscard]] std::span<const Junk::Core::Transform> restPose() const noexcept;
    [[nodiscard]] const Character::RagdollDescription& description() const noexcept;

    /// The parts of a character whose joints are at `globals` in its own space, which `place` puts into the world.
    [[nodiscard]] PartPlaces partsOf(std::span<const Junk::Core::Transform> globals, const Junk::Core::Transform& place)
        const;

    /// How each part would be turned against the one it hangs from, of a body whose `parts` are like this, once it is
    /// `share` of the way to holding its arms out and drawing its knees up and its head in, as people do who fall.
    /// `ahead` tells how much they fall on their face, from -1, on their back, to 1.
    [[nodiscard]] std::array<Junk::Core::Transform, PART_COUNT>
    braced(const PartPlaces& parts, float ahead, float share) const;

    /// Turns the joints in `locals`, each against its parent, so that the parts are turned as in `parts`. Joints that
    /// no part moves stay as they are.
    void turnJoints(const PartPlaces& parts, std::span<Junk::Core::Quat> locals) const;

private:
    /// The joints that share the turn of a part against the one it hangs from, and how much of it each takes.
    struct Bend {
        std::array<std::size_t, 4> m_joints{};
        std::array<float, 4> m_shares{};
        std::size_t m_count = 0;
    };

    HumanRagdoll() = default;
    [[nodiscard]] Junk::Core::Quat between(std::size_t from, std::size_t to, std::span<const Junk::Core::Quat>) const;
    void describe(const Creator::BodyShape& body, const std::array<std::vector<Junk::Core::Vec3>, PART_COUNT>& skin);

    const Creator::BodySpace* m_space = nullptr;
    /// The joint between each part and the one it hangs from, and the one at the end of a limb.
    std::array<std::size_t, PART_COUNT> m_joints{};
    std::array<std::size_t, PART_COUNT> m_ends{};
    std::array<Bend, PART_COUNT> m_bends{};
    Junk::Animation::Rig m_rig{};
    std::vector<Junk::Core::Transform> m_rest{};
    Character::RagdollDescription m_description{};
    /// The axis each limb's lower part bends about, and which way each limb goes at rest.
    std::array<Junk::Core::Vec3, PART_COUNT> m_hinges{};
    std::array<Junk::Core::Vec3, PART_COUNT> m_ways{};
};

}  // namespace MakersDozen::Tumbling
