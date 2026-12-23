#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/BodySpace.h"

namespace MakersDozen::Creator {

/// How thick an arm is at the points that are kept out of the body, in metres from the bone to the skin.
struct ArmGirth {
    float m_elbow = 0.0f;
    float m_forearm = 0.0f;
    float m_wrist = 0.0f;
    float m_hand = 0.0f;
};

/// Keeps a body's arms out of its trunk and thighs. The body is measured once: how far its skin is from a line through
/// each part, all the way around and along it. Asking for the way out of a posed body is then two look-ups per part.
class LimbGuard final {
public:
    /// Prepares to measure bodies of `space`. Returns `nullptr`, after logging the reason, when the rig lacks a joint
    /// the guard needs.
    [[nodiscard]] static std::unique_ptr<LimbGuard> create(const BodySpace& space);

    /// Guards `body` from now on, with clothes that stand `clothing` metres off its skin.
    void measure(const BodyShape& body, float clothing);

    [[nodiscard]] const ArmGirth& girth() const noexcept;

    /// How far a ball of `radius` around `point` has to move to leave the trunk and thighs of the body whose joints are
    /// at `posed`; zero when it is outside.
    [[nodiscard]] Junk::Core::Vec3
    wayOut(std::span<const Junk::Core::Transform> posed, const Junk::Core::Vec3& point, float radius) const;

private:
    static constexpr std::size_t RINGS = 24;
    static constexpr std::size_t SPOKES = 24;

    /// A part of the body around a line, at rest.
    struct Girth {
        Junk::Core::Vec3 m_from{};
        Junk::Core::Vec3 m_along{};
        Junk::Core::Vec3 m_right{};
        Junk::Core::Vec3 m_front{};
        float m_length = 0.0f;
        std::array<std::array<float, SPOKES>, RINGS> m_reach{};
    };

    /// The way out of a part, at rest.
    struct Exit {
        Junk::Core::Vec3 m_way{};
        float m_depth = 0.0f;
    };

    LimbGuard() = default;
    [[nodiscard]] static Girth measured(
        const Junk::Core::Vec3& from,
        const Junk::Core::Vec3& to,
        std::span<const std::uint32_t> vertices,
        std::span<const Junk::Core::Vec3> places);
    [[nodiscard]] static Exit exitOf(const Girth& part, const Junk::Core::Vec3& point, float radius);

    std::vector<std::size_t> m_spine;
    std::array<std::size_t, 2> m_thighs{};
    std::array<std::size_t, 2> m_knees{};
    std::size_t m_shoulder = 0;
    std::array<std::size_t, 3> m_arm{};
    std::vector<std::uint32_t> m_trunkVertices;
    std::array<std::vector<std::uint32_t>, 2> m_thighVertices;
    std::vector<std::uint32_t> m_forearmVertices;
    std::vector<Junk::Core::Vec3> m_rest;
    std::array<Girth, 3> m_parts{};
    ArmGirth m_girth{};
    float m_clothing = 0.0f;
};

}  // namespace MakersDozen::Creator
