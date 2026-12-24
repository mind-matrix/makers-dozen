#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"

namespace MakersDozen::Creator {

/// The last joints of the rig, which carry the flesh around shoulders, hips, elbows and knees. No clip turns them: each
/// moves with its parent, and beyond that by a polynomial in how the joints beside it are turned. The polynomials were
/// fitted to simulated flesh by `training/creator_export/export_flesh.py`. Immutable.
class FleshJoints final {
public:
    /// Reads the arrays `fleshDrivers`, `fleshPolynomials` and `fleshLimbs` of `body.mdca`, whose rig is `parents`.
    /// Returns `nullptr`, after logging the reason, when they do not fit it.
    [[nodiscard]] static std::unique_ptr<FleshJoints> create(
        const ArrayFile& body,
        std::span<const std::int16_t> parents);

    /// The first of them; all joints from it on carry flesh.
    [[nodiscard]] std::size_t first() const noexcept;

    /// Works out where they are, relative to their parents, in `locals`. `globals` has every joint before them in the
    /// character's space, `rest` all joints at rest, and `scale` is how many times as tall as the template the body is.
    void carry(
        std::span<const Junk::Core::Transform> globals,
        std::span<const Junk::Core::Vec3> rest,
        float scale,
        std::span<Junk::Core::Transform> locals) const;

    /// How much of the flesh that the joint `joint` carries lies on the bone of the joint `bone`, from 0 to 1. Any
    /// other joint carries what lies on its own bone.
    [[nodiscard]] float shareOf(std::size_t joint, std::size_t bone) const;

private:
    static constexpr std::size_t DRIVERS = 2;
    static constexpr std::size_t TERMS = 27;
    static constexpr std::size_t VALUES = 6;

    struct Driver {
        std::size_t m_joint = 0;
        std::size_t m_against = 0;
    };

    struct Carrier {
        std::size_t m_parent = 0;
        std::array<Driver, DRIVERS> m_drivers{};
        std::size_t m_driverCount = 0;
        /// What each term of the polynomial adds: to the turn, as an axis times radians, then to the move, in metres.
        std::array<std::array<float, VALUES>, TERMS> m_polynomial{};
    };

    FleshJoints() = default;

    std::size_t m_first = 0;
    std::vector<Carrier> m_carriers;
    std::vector<std::uint8_t> m_limbs;
};

}  // namespace MakersDozen::Creator
