#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/WornCloth.h"

namespace MakersDozen::Creator {

/// A place of a body where things are carried.
enum class AttachPoint : std::uint8_t {
    LEFT_PALM,
    LEFT_WRIST,
    LEFT_FOREARM,
    LEFT_HIP,
    LEFT_THIGH,
    LEFT_SHOULDER,
    LEFT_SHOULDER_TOP,
    RIGHT_PALM,
    RIGHT_WRIST,
    RIGHT_FOREARM,
    RIGHT_HIP,
    RIGHT_THIGH,
    RIGHT_SHOULDER,
    RIGHT_SHOULDER_TOP,
    BACK,
    LOWER_BACK,
    CHEST,
    BELLY,
    HEAD,
};

inline constexpr std::size_t ATTACH_POINT_COUNT = 19;

/// The name of `point` in files and events, such as `left-hip`.
[[nodiscard]] std::string_view attachPointName(AttachPoint point);

/// The point that `name` names.
[[nodiscard]] std::optional<AttachPoint> findAttachPoint(std::string_view name);

/// Where a body carries things: on the skin, or on the clothes over it, whatever its size. The axes of each point are
/// those of a thing that lies there: +Z away from the body, +Y up the body, or towards the fingers on an arm.
class AttachPoints final {
public:
    /// Reads the points from `holds.mdca` for the bodies of `space`. Returns `nullptr`, after logging the reason, when
    /// it is incomplete.
    [[nodiscard]] static std::unique_ptr<AttachPoints> create(const ArrayFile& holds, const BodySpace& space);

    /// Lays the points on `body` in `clothes` from now on.
    void fit(const BodyShape& body, std::span<const WornCloth> clothes);

    /// The joint that carries `point`.
    [[nodiscard]] std::size_t joint(AttachPoint point) const noexcept;

    /// Where `point` is relative to its joint.
    [[nodiscard]] const Junk::Core::Transform& onJoint(AttachPoint point) const noexcept;

    /// Where `point` is on the body whose joints are at `globals`.
    [[nodiscard]] Junk::Core::Transform at(AttachPoint point, std::span<const Junk::Core::Transform> globals)
        const noexcept;

private:
    /// How many points of the skin carry each point.
    static constexpr std::size_t SKIN = 16;

    struct Point {
        std::size_t m_joint = 0;
        std::array<std::uint16_t, SKIN> m_skin{};
        std::array<float, SKIN> m_shares{};
        Junk::Core::Quat m_axes{};
        /// How far around it skin and clothes hold a thing off.
        float m_clothes = 0.0f;
        Junk::Core::Transform m_onJoint{};
    };

    AttachPoints() = default;

    std::array<Point, ATTACH_POINT_COUNT> m_points{};
};

}  // namespace MakersDozen::Creator
