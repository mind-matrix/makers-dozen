#include "MakersDozen/Creator/SurfaceMap.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

/// How many texels wide the seam around the surface is that takes the value of its edge.
constexpr int SEAM = 8;
constexpr std::array<std::array<int, 2>, 8> AROUND{
    {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}}};

/// The values being laid out, and which texels have one.
struct Layout {
    int m_side = 0;
    std::vector<Vec3> m_values{};
    std::vector<bool> m_isKnown{};
};

float cross(const Vec2& a, const Vec2& b) {
    return a.x * b.y - a.y * b.x;
}

void fill(Layout& layout, const std::array<Vec2, 3>& corners, const std::array<Vec3, 3>& values) {
    const float whole = cross(corners[1] - corners[0], corners[2] - corners[0]);
    if (whole == 0.0f) {
        return;
    }
    const auto [left, right] = std::minmax({corners[0].x, corners[1].x, corners[2].x});
    const auto [top, bottom] = std::minmax({corners[0].y, corners[1].y, corners[2].y});
    const auto within = [&](float place) { return std::clamp(static_cast<int>(place), 0, layout.m_side - 1); };
    for (int row = within(top - 0.5f); row <= within(bottom + 0.5f); ++row) {
        for (int column = within(left - 0.5f); column <= within(right + 0.5f); ++column) {
            const Vec2 at{static_cast<float>(column) + 0.5f, static_cast<float>(row) + 0.5f};
            const float first = cross(corners[1] - at, corners[2] - at) / whole;
            const float second = cross(corners[2] - at, corners[0] - at) / whole;
            const float third = 1.0f - first - second;
            if (first >= 0.0f && second >= 0.0f && third >= 0.0f) {
                const auto texel = static_cast<std::size_t>(row * layout.m_side + column);
                layout.m_values[texel] = values[0] * first + values[1] * second + values[2] * third;
                layout.m_isKnown[texel] = true;
            }
        }
    }
}

/// Gives the texels next to known ones their mean.
void widen(Layout& layout) {
    const std::vector<bool> isKnown = layout.m_isKnown;
    for (int row = 0; row < layout.m_side; ++row) {
        for (int column = 0; column < layout.m_side; ++column) {
            const auto texel = static_cast<std::size_t>(row * layout.m_side + column);
            if (isKnown[texel]) {
                continue;
            }
            Vec3 sum;
            float count = 0.0f;
            for (const auto& [across, down] : AROUND) {
                const int x = column + across;
                const int y = row + down;
                const auto beside = static_cast<std::size_t>(y * layout.m_side + x);
                if (x >= 0 && y >= 0 && x < layout.m_side && y < layout.m_side && isKnown[beside]) {
                    sum = sum + layout.m_values[beside];
                    count += 1.0f;
                }
            }
            if (count > 0.0f) {
                layout.m_values[texel] = sum * (1.0f / count);
                layout.m_isKnown[texel] = true;
            }
        }
    }
}

}  // namespace

ColourImage
surfaceMap(const RefinedSurface& surface, std::span<const Vec2> uvs, std::span<const Vec3> values, std::uint32_t side) {
    const std::size_t texels = std::size_t{side} * side;
    Layout layout{
        .m_side = static_cast<int>(side),
        .m_values = std::vector<Vec3>(texels),
        .m_isKnown = std::vector<bool>(texels, false)};
    for (std::size_t corner = 0; corner < surface.triangles().size(); corner += 3) {
        std::array<Vec2, 3> corners{};
        std::array<Vec3, 3> colours{};
        for (std::size_t at = 0; at < corners.size(); ++at) {
            corners[at] = uvs[surface.triangles()[corner + at]] * static_cast<float>(side);
            colours[at] = values[surface.triangles()[corner + at]];
        }
        fill(layout, corners, colours);
    }
    for (int ring = 0; ring < SEAM; ++ring) {
        widen(layout);
    }
    ColourImage map{.m_width = side, .m_height = side};
    map.m_texels.reserve(texels * 4);
    const auto encoded = [](float value) {
        return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
    };
    for (const Vec3& value : layout.m_values) {
        map.m_texels.insert(map.m_texels.end(), {encoded(value.x), encoded(value.y), encoded(value.z), 255});
    }
    return map;
}

}  // namespace MakersDozen::Creator
