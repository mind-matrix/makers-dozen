#include "MakersDozen/Creator/HairPress.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

/// How far beneath what lies on it hair ends, in metres: the thickness of a drawn strand, and what the curve through
/// its points strays from the lines between them.
constexpr float BENEATH = 0.0018f;
/// How much closer than that hair comes to what lies on it to stand up from the skin, in metres.
constexpr float YIELD = 0.0005f;
/// How high hair stands at least, in metres, however little room there is.
constexpr float LEAST_HAIR = 0.0012f;
/// How far apart the places are at which a surface is looked at, in metres: closer than the cells of the map.
constexpr float LOOK_APART = 0.004f;
constexpr float FREE = 10.0f;
/// Hair this far beneath what lies on it, in metres, is held by it.
constexpr float CLOSE = 0.004f;
/// How much more room hair has one, two, three and four cells beside what lies on it, in metres.
constexpr std::array RISES{0.004f, 0.010f, 0.019f, 0.030f};
/// How far apart the places are at which the line between two points of a strand is looked at, in metres.
constexpr float LINE_APART = 0.006f;
constexpr float MOST_LOOKS = 4.0f;

constexpr std::size_t ROWS = DirectionMap::ROWS;
constexpr std::size_t COLUMNS = DirectionMap::COLUMNS;

/// Notes how close to the middle of the head the triangle `a`, `b`, `c`, whose corners are measured from there, comes
/// in each direction.
void look(const Vec3& a, const Vec3& b, const Vec3& c, std::vector<float>& reaches) {
    const float longest = std::sqrt(std::max({dot(b - a, b - a), dot(c - a, c - a), dot(c - b, c - b)}));
    const int steps = std::max(static_cast<int>(std::ceil(longest / LOOK_APART)), 1);
    const float each = 1.0f / static_cast<float>(steps);
    for (int along = 0; along <= steps; ++along) {
        for (int up = 0; along + up <= steps; ++up) {
            const Vec3 place =
                a + (b - a) * (static_cast<float>(along) * each) + (c - a) * (static_cast<float>(up) * each);
            const float far = length(place);
            for (const std::size_t cell : DirectionMap::cellsAround(place)) {
                reaches[cell] = std::min(reaches[cell], far);
            }
        }
    }
}

/// Lets the hair beside what lies on it rise again.
void riseBeside(std::vector<float>& reaches) {
    for (const float rise : RISES) {
        const std::vector<float> before = reaches;
        const auto at = [&](std::size_t row, std::size_t column) { return before[row * COLUMNS + column % COLUMNS]; };
        for (std::size_t row = 0; row < ROWS; ++row) {
            for (std::size_t column = 0; column < COLUMNS; ++column) {
                float& reach = reaches[row * COLUMNS + column];
                if (reach < FREE) {
                    continue;
                }
                float beside = std::min(at(row, column + 1), at(row, column + COLUMNS - 1));
                beside = row > 0 ? std::min(beside, at(row - 1, column)) : beside;
                beside = row + 1 < ROWS ? std::min(beside, at(row + 1, column)) : beside;
                reach = beside < FREE ? beside + rise : reach;
            }
        }
    }
}

/// Where the curve through the points of `strand` is halfway to the point `at` from the one before.
Vec3 halfwayBefore(std::span<const Vec3> strand, std::size_t at) {
    const Vec3& before = strand[at >= 2 ? at - 2 : 0];
    const Vec3& after = strand[std::min(at + 1, strand.size() - 1)];
    return (strand[at - 1] + strand[at]) * (9.0f / 16.0f) - (before + after) * (1.0f / 16.0f);
}

}  // namespace

struct HairPress::Reach {
    std::vector<float> m_values;
    float m_least = FREE;
    float m_lowest = 1.0f;

    Reach(std::span<const Piece> worn, const Vec3& middle) : m_values(DirectionMap::CELLS, FREE) {
        for (const Piece& piece : worn) {
            const auto corner = [&](std::size_t at) { return piece.m_positions[piece.m_triangles[at]] - middle; };
            for (std::size_t at = 0; at + 2 < piece.m_triangles.size(); at += 3) {
                look(corner(at), corner(at + 1), corner(at + 2), m_values);
            }
        }
        riseBeside(m_values);
        for (std::size_t cell = 0; cell < m_values.size(); ++cell) {
            if (m_values[cell] < FREE) {
                m_values[cell] -= BENEATH;
                m_least = std::min(m_least, m_values[cell]);
                const float row = static_cast<float>(cell / COLUMNS) - 1.0f;
                const float rise = (row / static_cast<float>(ROWS) - 0.5f) * std::numbers::pi_v<float>;
                m_lowest = std::min(m_lowest, std::sin(rise));
            }
        }
    }
};

HairPress::HairPress(std::span<const Piece> worn, const Vec3& middle) : HairPress(Reach(worn, middle), middle) {
}

HairPress::HairPress(Reach reach, const Vec3& middle) :
        m_middle(middle), m_reaches(std::move(reach.m_values)), m_least(reach.m_least), m_lowest(reach.m_lowest) {
}

float HairPress::reachAt(const Vec3& point) const {
    return m_reaches.at(point - m_middle);
}

bool HairPress::covers(const Vec3& point) const {
    return reachAt(point) - length(point - m_middle) < CLOSE;
}

bool HairPress::isClear(const Vec3& away, float far) const {
    return far <= m_least || away.y < m_lowest * far;
}

bool HairPress::pressLines(std::span<Vec3> points) const {
    bool isMoved = false;
    for (std::size_t at = 1; at < points.size(); ++at) {
        const float apart = length(points[at] - points[at - 1]);
        const float looks = std::min(std::ceil(apart / LINE_APART), MOST_LOOKS);
        for (float look = 1.0f; look < looks; look += 1.0f) {
            const float share = look / looks;
            const Vec3 away = lerp(points[at - 1], points[at], share) - m_middle;
            const float far = length(away);
            if (isClear(away, far)) {
                continue;
            }
            const float over = far - m_reaches.at(away);
            if (over > 0.0f) {
                const float left = 1.0f - share;
                const Vec3 push = away * (over / (far * (left * left + share * share)));
                points[at - 1] -= push * left;
                points[at] -= push * share;
                isMoved = true;
            }
        }
    }
    return isMoved;
}

void HairPress::press(std::span<Vec3> strand, const SkinDistanceInterface& skin) const {
    std::size_t first = strand.size();
    std::size_t last = 0;
    bool isMoved = false;
    for (std::size_t at = 1; at < strand.size(); ++at) {
        const Vec3 away = strand[at] - m_middle;
        const float far = length(away);
        const float reach = isClear(away, far) ? FREE : m_reaches.at(away);
        if (reach < FREE) {
            first = std::min(first, at);
            last = at;
        }
        if (far > reach) {
            strand[at] = m_middle + away * (reach / far);
            isMoved = true;
        }
    }
    if (first > last) {
        return;
    }
    first = std::max<std::size_t>(first, 2) - 1;
    last = std::min(last + 2, strand.size());
    const std::span<Vec3> beneath = strand.subspan(first, last - first);
    const bool isInside = !pressLines(beneath);
    if (isInside && !isMoved) {
        return;
    }
    if (!isInside) {
        pressLines(beneath);
    }
    for (std::size_t at = first; at < last; ++at) {
        const float height = skin.at(strand[at]).m_distance;
        strand[at] += normalize(strand[at] - m_middle) * std::max(LEAST_HAIR - height, 0.0f);
    }
    for (std::size_t at = first; at < last; ++at) {
        const float lift = LEAST_HAIR - skin.at(halfwayBefore(strand, at)).m_distance;
        strand[at] = lifted(strand[at], lift);
        strand[at - 1] = at > 1 ? lifted(strand[at - 1], lift) : strand[0];
    }
}

Vec3 HairPress::lifted(const Vec3& place, float lift) const {
    const Vec3 away = place - m_middle;
    const float far = length(away);
    const float room = m_reaches.at(away) + YIELD - far;
    return place + away * (std::max(std::min(lift, room), 0.0f) / far);
}

}  // namespace MakersDozen::Creator
