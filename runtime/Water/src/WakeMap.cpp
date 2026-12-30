#include "MakersDozen/Water/WakeMap.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace MakersDozen::Water {

using Junk::Core::Vec3;

namespace {

/// How long a step of the ripples is, in seconds, and how many there are at most for a frame.
constexpr float STEP = 1.0f / 30.0f;
constexpr int MOST_STEPS = 4;
/// How fast ripples run, in metres a second.
constexpr float SPEED = 2.6f;
/// How long ripples and foam last, in seconds.
constexpr float RIPPLES_LAST = 2.2f;
constexpr float FOAM_LASTS = 3.4f;
/// How much of its foam a cell shares with its neighbours in a step.
constexpr float SPREADING = 0.035f;
constexpr float HIGHEST = 0.45f;
/// How much faster the water rises after a step for each metre that its neighbours stand above it.
constexpr float PULL = SPEED * SPEED / (WakeMap::CELL * WakeMap::CELL) * STEP;
/// What no longer shows: a height in metres and a share of foam.
constexpr float FLAT = 2.0e-4f;
constexpr float CLEAR = 4.0e-3f;

constexpr long COUNT = static_cast<long>(WakeMap::SIDE);

/// `cell` brought into the map, which repeats.
std::size_t wrapped(long cell) {
    const long rest = cell % COUNT;
    return static_cast<std::size_t>(rest < 0 ? rest + COUNT : rest);
}

long cellOf(float place) {
    return static_cast<long>(std::floor(place / WakeMap::CELL));
}

}  // namespace

WakeMap::WakeMap() : m_cells(SIDE * SIDE), m_rises(SIDE * SIDE) {
}

void WakeMap::stillColumn(std::size_t column) {
    for (std::size_t index = column; index < m_cells.size(); index += SIDE) {
        m_cells[index] = {};
        m_rises[index] = 0.0f;
    }
}

void WakeMap::stillRow(std::size_t row) {
    std::fill_n(m_cells.begin() + static_cast<std::ptrdiff_t>(row * SIDE), SIDE, Cell{});
    std::fill_n(m_rises.begin() + static_cast<std::ptrdiff_t>(row * SIDE), SIDE, 0.0f);
}

void WakeMap::follow(const Vec3& middle) {
    m_middle = middle;
    const long column = cellOf(middle.x);
    const long row = cellOf(middle.z);
    if (column == m_column && row == m_row) {
        return;
    }
    if (!m_isStill) {
        const auto isNew = [](std::size_t cell, long before, long now) {
            const long first = now - COUNT / 2;
            const long place = first + static_cast<long>(wrapped(static_cast<long>(cell) - first));
            return place < before - COUNT / 2 || place >= before + COUNT / 2;
        };
        for (std::size_t cell = 0; cell < SIDE; ++cell) {
            if (isNew(cell, m_column, column)) {
                stillColumn(cell);
            }
            if (isNew(cell, m_row, row)) {
                stillRow(cell);
            }
        }
    }
    m_column = column;
    m_row = row;
}

void WakeMap::push(const Vec3& at, float radius, float lift, float foam) {
    const float reach = std::max(radius, CELL);
    const auto cells = static_cast<long>(std::ceil(reach / CELL));
    const long column = cellOf(at.x);
    const long row = cellOf(at.z);
    if (std::abs(column - m_column) + cells >= COUNT / 2 || std::abs(row - m_row) + cells >= COUNT / 2) {
        return;
    }
    m_isStill = false;
    for (long down = row - cells; down <= row + cells; ++down) {
        for (long across = column - cells; across <= column + cells; ++across) {
            const float x = (static_cast<float>(across) + 0.5f) * CELL - at.x;
            const float z = (static_cast<float>(down) + 0.5f) * CELL - at.z;
            const float share = std::max(1.0f - (x * x + z * z) / (reach * reach), 0.0f);
            Cell& cell = m_cells[wrapped(down) * SIDE + wrapped(across)];
            cell.m_height = std::clamp(cell.m_height + lift * share, -HIGHEST, HIGHEST);
            cell.m_foam = std::min(cell.m_foam + foam * share, 1.0f);
        }
    }
}

bool WakeMap::advance(float seconds) {
    if (m_isStill) {
        m_waiting = 0.0f;
        return false;
    }
    m_waiting += seconds;
    int steps = 0;
    while (m_waiting >= STEP && !m_isStill) {
        m_waiting = steps < MOST_STEPS ? m_waiting - STEP : 0.0f;
        step();
        ++steps;
    }
    return steps > 0;
}

void WakeMap::step() {
    const float slowing = std::exp(-STEP / RIPPLES_LAST);
    const float fading = std::exp(-STEP / FOAM_LASTS);
    for (std::size_t row = 0; row < SIDE; ++row) {
        const std::size_t above = (row + SIDE - 1) % SIDE * SIDE;
        const std::size_t below = (row + 1) % SIDE * SIDE;
        const std::size_t own = row * SIDE;
        for (std::size_t column = 0; column < SIDE; ++column) {
            const std::size_t left = own + (column + SIDE - 1) % SIDE;
            const std::size_t right = own + (column + 1) % SIDE;
            const float around = m_cells[above + column].m_height + m_cells[below + column].m_height +
                                 m_cells[left].m_height + m_cells[right].m_height;
            const float bend = around - 4.0f * m_cells[own + column].m_height;
            m_rises[own + column] = (m_rises[own + column] + bend * PULL) * slowing;
        }
    }
    float highest = 0.0f;
    float whitest = 0.0f;
    std::array<float, SIDE> above{};
    for (std::size_t row = 0; row < SIDE; ++row) {
        float before = 0.0f;
        for (std::size_t column = 0; column < SIDE; ++column) {
            const std::size_t index = row * SIDE + column;
            Cell& cell = m_cells[index];
            const float foam = cell.m_foam;
            const float after = column + 1 < SIDE ? m_cells[index + 1].m_foam : foam;
            const float below = row + 1 < SIDE ? m_cells[index + SIDE].m_foam : foam;
            const float around = above[column] + before + after + below;
            cell.m_foam = std::max(foam + SPREADING * (around - 4.0f * foam), 0.0f) * fading;
            before = foam;
            above[column] = foam;
            cell.m_height = std::clamp((cell.m_height + m_rises[index] * STEP) * slowing, -HIGHEST, HIGHEST);
            highest = std::max(highest, std::abs(cell.m_height));
            whitest = std::max(whitest, cell.m_foam);
        }
    }
    stillColumn(wrapped(m_column - COUNT / 2));
    stillRow(wrapped(m_row - COUNT / 2));
    if (highest < FLAT && whitest < CLEAR) {
        clear();
    }
}

WakeMap::Cell WakeMap::at(float x, float z) const noexcept {
    const long column = cellOf(x);
    const long row = cellOf(z);
    if (column < m_column - COUNT / 2 || column >= m_column + COUNT / 2 || row < m_row - COUNT / 2 ||
        row >= m_row + COUNT / 2) {
        return {};
    }
    return m_cells[wrapped(row) * SIDE + wrapped(column)];
}

std::span<const WakeMap::Cell> WakeMap::cells() const noexcept {
    return m_cells;
}

const Vec3& WakeMap::middle() const noexcept {
    return m_middle;
}

void WakeMap::clear() {
    std::ranges::fill(m_cells, Cell{});
    std::ranges::fill(m_rises, 0.0f);
    m_isStill = true;
}

}  // namespace MakersDozen::Water
