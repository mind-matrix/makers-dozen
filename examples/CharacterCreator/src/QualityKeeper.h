#pragma once

#include <cstddef>
#include <optional>
#include <string_view>

namespace MakersDozen::CharacterCreator {

/// What a level of quality draws, as shares of the most the device's tier draws.
struct QualityLevel {
    /// The share of the picture's width and height.
    float m_scale = 1.0f;
    /// The share of the strands of hair.
    float m_hair = 1.0f;
};

/// Which levels of quality may be used.
enum class QualityWish {
    /// All of them.
    AUTO,
    /// The upper half.
    HIGH,
    /// The lowest two.
    LOW,
};

/// The wish named `"auto"`, `"high"` or `"low"`, or `std::nullopt`.
[[nodiscard]] std::optional<QualityWish> parseQualityWish(std::string_view name) noexcept;

/// Finds the best quality at which the picture still moves smoothly: goes down a level when frames take too long, which
/// low levels allow more time for, and up again once they have come quickly for a while. A level that was too slow is
/// not tried again until `retry`, so that the picture does not keep changing.
class QualityKeeper final {
public:
    /// How many levels there are.
    static constexpr std::size_t LEVELS = 6;

    /// Starts at the level `first`, or the highest there is.
    explicit QualityKeeper(std::size_t first) noexcept;

    /// Keeps to the levels of `wish` from now on, and starts from the highest of them unless it is `QualityWish::AUTO`.
    void choose(QualityWish wish) noexcept;

    /// Never goes above the level `highest` from now on.
    void cap(std::size_t highest) noexcept;

    /// Lets the levels be tried again that were too slow: something else is seen now.
    void retry() noexcept;

    /// Takes a frame that came `seconds` after the one before. Frames in which the program was `busy` with something
    /// other than drawing do not count. Returns whether the level has changed.
    bool advance(float seconds, bool busy) noexcept;

    /// The level drawn at, from 0 to `LEVELS` - 1.
    [[nodiscard]] std::size_t index() const noexcept;
    [[nodiscard]] const QualityLevel& level() const noexcept;

private:
    [[nodiscard]] std::size_t lowest() const noexcept;
    [[nodiscard]] std::size_t highest() const noexcept;
    void move(std::size_t level) noexcept;

    QualityWish m_wish = QualityWish::AUTO;
    std::size_t m_level = 0;
    std::size_t m_cap = LEVELS - 1;
    /// The lowest level that was too slow, or `LEVELS`.
    std::size_t m_tooHigh = LEVELS;
    float m_sum = 0.0f;
    float m_longest = 0.0f;
    int m_frames = 0;
    int m_calm = 0;
};

}  // namespace MakersDozen::CharacterCreator
