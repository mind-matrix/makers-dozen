#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/WornCloth.h"

namespace MakersDozen::Creator {

/// How thick an arm is at the points that are kept out of the body, in metres from the bone to the skin.
struct ArmGirth {
    float m_elbow = 0.0f;
    float m_forearm = 0.0f;
    float m_wrist = 0.0f;
    float m_hand = 0.0f;
};

/// The end of a finger at rest.
struct FingerEnd {
    /// The middle of the fingertip, from the finger's last joint.
    Junk::Core::Vec3 m_tip{};
    float m_radius = 0.0f;
};

/// What has to stay outside of the body.
struct GuardedBall {
    Junk::Core::Vec3 m_centre{};
    float m_radius = 0.0f;
    /// Whether it presses loose clothes against the body rather than staying outside of them.
    bool m_leansOnCloth = false;
    /// Whether it may be where something hangs at the body.
    bool m_ignoresHanging = false;
};

/// Keeps a body's arms and fingers out of its trunk and thighs and the clothes on them. The body is measured once: how
/// far its skin and clothes are from a line through each part, all the way around and along it. Asking for the way out
/// of a posed body is then two look-ups per part.
class LimbGuard final {
public:
    static constexpr std::size_t FINGERS = 5;

    /// Prepares to measure bodies of `space`. Returns `nullptr`, after logging the reason, when the rig lacks a joint
    /// the guard needs.
    [[nodiscard]] static std::unique_ptr<LimbGuard> create(const BodySpace& space);

    /// Guards `body` in `clothes`, given from the skin outwards, from now on.
    void measure(const BodyShape& body, std::span<const WornCloth> clothes);

    /// Guards what hangs at the body over its clothes as well, such as a sword, until the next body is measured.
    void add(const WornCloth& hanging);

    /// How thick the arms are, with their sleeves.
    [[nodiscard]] const ArmGirth& girth() const noexcept;

    /// The ends of the left hand's fingers from the thumb on. Those of the right hand are their mirror images.
    [[nodiscard]] const std::array<FingerEnd, FINGERS>& fingerEnds() const noexcept;

    /// How far `ball` has to move to leave the trunk and thighs of the body whose joints are at `posed`; zero when it
    /// is outside.
    [[nodiscard]] Junk::Core::Vec3 wayOut(std::span<const Junk::Core::Transform> posed, const GuardedBall& ball) const;

private:
    static constexpr std::size_t RINGS = 24;
    static constexpr std::size_t SPOKES = 24;

    enum class Limb : std::uint8_t { NONE, TRUNK, LEFT_THIGH, RIGHT_THIGH, FOREARM, COUNT };

    using Reaches = std::array<std::array<float, SPOKES>, RINGS>;

    /// A part of the body around a line, at rest.
    struct Girth {
        Junk::Core::Vec3 m_from{};
        Junk::Core::Vec3 m_along{};
        Junk::Core::Vec3 m_right{};
        Junk::Core::Vec3 m_front{};
        float m_length = 0.0f;
        /// How far the clothes are from the line, and how far when they are leant on.
        Reaches m_reach{};
        Reaches m_leantOn{};
        /// `m_reach` without what hangs over the clothes.
        Reaches m_dressed{};
        /// The greatest of `m_reach`.
        float m_furthest = 0.0f;
    };

    /// The way out of a part, at rest.
    struct Exit {
        Junk::Core::Vec3 m_way{};
        float m_depth = 0.0f;
    };

    using Places = std::vector<Junk::Core::Vec3>;
    /// The places of a body or garment that move with each limb.
    using Limbs = std::array<Places, static_cast<std::size_t>(Limb::COUNT)>;

    LimbGuard() = default;
    /// The limb that moves most of a vertex, and by how much, in 255ths.
    [[nodiscard]] std::pair<Limb, int> limbOf(const JointInfluences& influences) const;
    /// How far `places` are from the line of `part`.
    [[nodiscard]] static Reaches reachesOf(const Girth& part, std::span<const Junk::Core::Vec3> places);
    [[nodiscard]] static float furthestOf(const Reaches& reaches);
    /// The part from `from` to `to` under `skin`.
    [[nodiscard]] static Girth
    measured(const Junk::Core::Vec3& from, const Junk::Core::Vec3& to, std::span<const Junk::Core::Vec3> skin);
    /// Puts `cloth`, which keeps the share `firmness` of its thickness when it is leant on, over `part`.
    static void cover(Girth& part, std::span<const Junk::Core::Vec3> cloth, float firmness);
    /// How far `places` on a forearm are from its bone on average, near the elbow, in the middle and near the wrist.
    [[nodiscard]] std::array<float, 3> forearmReach(std::span<const Junk::Core::Vec3> places) const;
    void measureFingers(std::span<const Junk::Core::Vec3> skin);
    /// The way out of `part` for a ball of `radius` around `point`, when it reaches as far as `reaches`.
    [[nodiscard]] static Exit
    exitOf(const Girth& part, const Reaches& reaches, const Junk::Core::Vec3& point, float radius);

    std::vector<std::size_t> m_spine;
    std::array<std::size_t, 2> m_thighs{};
    std::array<std::size_t, 2> m_knees{};
    std::size_t m_shoulder = 0;
    std::array<std::size_t, 3> m_arm{};
    /// How much of what each joint carries belongs to each limb, from 0 to 1.
    std::vector<std::array<float, static_cast<std::size_t>(Limb::COUNT)>> m_limbShares;
    /// The vertices of the skin of each limb.
    std::array<std::vector<std::uint32_t>, static_cast<std::size_t>(Limb::COUNT)> m_vertices;
    std::array<std::size_t, FINGERS> m_lastJoints{};
    std::array<std::vector<std::uint32_t>, FINGERS> m_fingerVertices;
    std::vector<Junk::Core::Vec3> m_rest;
    std::array<Girth, 3> m_parts{};
    ArmGirth m_girth{};
    std::array<FingerEnd, FINGERS> m_fingerEnds{};
};

}  // namespace MakersDozen::Creator
