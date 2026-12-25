#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/SkinMark.h"

namespace MakersDozen::Creator {

/// A mark as it lies on the chart of its place.
struct LaidMark {
    /// Where its middle is on the chart, in metres.
    Junk::Core::Vec2 m_middle{};
    /// What the way from its middle to another place on the chart is multiplied by to be as long and to go the way it
    /// does on the skin: the symmetric matrix {{x, y}, {y, z}}.
    Junk::Core::Vec3 m_stretch{1.0f, 0.0f, 1.0f};
    /// Its print with that middle as the middle of its place.
    Print m_print{};
};

/// The parts of the skin laid out flat, so that what lies on a chart keeps its shape on the body. Immutable.
class SkinCharts final {
public:
    /// A point of a chart, as `charts.mdca` holds it.
    struct Point {
        /// Its place in the skin's texture, over 65535.
        std::array<std::uint16_t, 2> m_uv{};
        /// Its place on the chart in metres, to the right and down as seen from outside, over 32767.
        std::array<std::int16_t, 2> m_place{};
    };

    /// The triangles of a chart, as a part of `corners`.
    struct Part {
        std::uint32_t m_firstCorner = 0;
        std::uint32_t m_corners = 0;
    };

    /// Reads `charts.mdca`. Returns `nullptr`, after logging the reason, when it is incomplete.
    [[nodiscard]] static std::unique_ptr<SkinCharts> create(const ArrayFile& file);

    /// The points of all charts.
    [[nodiscard]] std::span<const Point> points() const noexcept;

    /// The corners of the triangles of all charts, as indices into `points`.
    [[nodiscard]] std::span<const std::uint32_t> corners() const noexcept;

    /// The chart `place` lies on.
    [[nodiscard]] Part chartOf(SkinPlace place) const noexcept;

    /// `mark` as it lies on its chart to have its shape and size on a body whose skin has its points at `skin`
    /// (`BodyShape::m_surface`).
    [[nodiscard]] LaidMark laid(const SkinMark& mark, std::span<const Junk::Core::Vec3> skin) const;

private:
    static constexpr std::size_t PLACES = static_cast<std::size_t>(SkinPlace::COUNT);

    SkinCharts() = default;
    /// How the chart `part` is stretched on the body `skin` within `reach` of `middle`, as `LaidMark::m_stretch`.
    [[nodiscard]] Junk::Core::Vec3 stretchAt(
        const Part& part,
        const Junk::Core::Vec2& middle,
        float reach,
        std::span<const Junk::Core::Vec3> skin) const;

    std::vector<Point> m_points;
    /// The point of the skin's surface each point is, or `BESIDE` for one that is not on the skin.
    std::vector<std::uint16_t> m_sources;
    std::vector<std::uint32_t> m_corners;
    std::vector<Part> m_parts;
    std::array<std::uint8_t, PLACES> m_charts{};
    /// Where the middle of each place lies on its chart, and in z how far the chart is turned there, in radians.
    std::array<Junk::Core::Vec3, PLACES> m_middles{};
};

}  // namespace MakersDozen::Creator
