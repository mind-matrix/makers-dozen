#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Water {

/// What is left behind on the water by whatever moves through it: ripples that spread, and foam that fades. It covers a
/// square around a place that it follows.
class WakeMap final {
public:
    /// How many cells it has along each side, and how large they are, in metres.
    static constexpr std::size_t SIDE = 256;
    static constexpr float CELL = 0.4f;
    static constexpr float WIDTH = CELL * static_cast<float>(SIDE);

    /// A cell: how far the water stands above the waves there, in metres, and how much of it is foam, from 0 to 1.
    struct Cell {
        float m_height = 0.0f;
        float m_foam = 0.0f;
    };

    WakeMap();

    /// Has it cover what is around `middle`. Whatever is too far from there now is still water.
    void follow(const Junk::Core::Vec3& middle);

    /// Lifts the water within about `radius` metres of `at` by `lift` metres, and adds `foam` to it.
    void push(const Junk::Core::Vec3& at, float radius, float lift, float foam);

    /// Moves the ripples on. Returns whether anything changed.
    bool advance(float seconds);

    /// The water at `x` and `z`; still water outside of the map.
    [[nodiscard]] Cell at(float x, float z) const noexcept;

    /// The cells, row by row along x. The place (x, z) is in the column `floor(x / CELL)` and the row
    /// `floor(z / CELL)`, both modulo `SIDE`.
    [[nodiscard]] std::span<const Cell> cells() const noexcept;
    [[nodiscard]] const Junk::Core::Vec3& middle() const noexcept;

    /// Still water everywhere.
    void clear();

private:
    void step();
    void stillColumn(std::size_t column);
    void stillRow(std::size_t row);

    std::vector<Cell> m_cells;
    /// How fast the water rises in each cell, in metres a second.
    std::vector<float> m_rises;
    /// The column and the row of the middle, counted from the origin of the world.
    long m_column = 0;
    long m_row = 0;
    Junk::Core::Vec3 m_middle{};
    /// How much time has passed since the last step.
    float m_waiting = 0.0f;
    /// Whether there is anything but still water.
    bool m_isStill = true;
};

}  // namespace MakersDozen::Water
