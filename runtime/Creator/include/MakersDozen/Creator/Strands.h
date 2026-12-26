#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Creator {

/// Many strands of hair at rest, each a line of points from its root to its tip.
struct Strands {
    std::vector<Junk::Core::Vec3> m_points{};
    /// Where each strand's points start in `m_points`, and at the end the number of points.
    std::vector<std::uint32_t> m_starts{0};
    /// The root each strand grows from.
    std::vector<std::uint32_t> m_roots{};
    /// The greatest width of a strand, in metres.
    float m_width = 0.0001f;

    [[nodiscard]] std::size_t count() const noexcept {
        return m_roots.size();
    }
    [[nodiscard]] std::span<const Junk::Core::Vec3> strand(std::size_t index) const {
        return std::span(m_points).subspan(m_starts[index], m_starts[index + 1] - m_starts[index]);
    }
    [[nodiscard]] std::span<Junk::Core::Vec3> strand(std::size_t index) {
        return std::span(m_points).subspan(m_starts[index], m_starts[index + 1] - m_starts[index]);
    }
};

}  // namespace MakersDozen::Creator
