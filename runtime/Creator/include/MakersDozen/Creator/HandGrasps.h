#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/ItemHolds.h"
#include "MakersDozen/Creator/LimbGuard.h"

namespace MakersDozen::Creator {

/// How many joints a finger has.
inline constexpr std::size_t FINGER_JOINTS = 3;

/// The turn of every joint of the fingers of a hand relative to the joint before it, from the thumb on.
using FingerTurns = std::array<Junk::Core::Quat, LimbGuard::FINGERS * FINGER_JOINTS>;

/// The ways hands hold things, and how the fingers close around a thing until they touch it.
class HandGrasps final {
public:
    /// Reads the grasps from `holds.mdca` for the bodies of `space`. Returns `nullptr`, after logging the reason, when
    /// it is incomplete.
    [[nodiscard]] static std::unique_ptr<HandGrasps> create(const ArrayFile& holds, const BodySpace& space);

    [[nodiscard]] std::optional<std::size_t> find(std::string_view name) const;

    /// The joints of the fingers of `hand`, in the order of `FingerTurns`.
    [[nodiscard]] const std::array<std::size_t, LimbGuard::FINGERS * FINGER_JOINTS>& joints(Hand hand) const noexcept;

    /// The fingers of `hand` in the grasp `grasp`, from held open for a `share` of 0 to closed for 1.
    [[nodiscard]] FingerTurns held(std::size_t grasp, Hand hand, float share) const;

    /// The fingers closed around the item of `grip` as far as the item lets them, on a body whose joints are at
    /// `joints` at rest and whose palm lies at `palm` relative to the wrist. `ends` are the ends of its left fingers.
    [[nodiscard]] FingerTurns around(
        const Grip& grip,
        const Junk::Core::Transform& palm,
        std::span<const Junk::Core::Vec3> joints,
        std::span<const FingerEnd> ends) const;

private:
    struct Grasp {
        std::string m_name{};
        /// Of each hand.
        std::array<FingerTurns, 2> m_open{};
        std::array<FingerTurns, 2> m_closed{};
    };

    HandGrasps() = default;

    std::vector<Grasp> m_grasps;
    std::array<std::array<std::size_t, LimbGuard::FINGERS * FINGER_JOINTS>, 2> m_joints{};
    std::array<std::size_t, 2> m_wrists{};
};

}  // namespace MakersDozen::Creator
