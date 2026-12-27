#pragma once

#include <array>
#include <cstddef>
#include <limits>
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
    /// The highest two.
    HIGH,
    /// The lowest two.
    LOW,
};

/// The wish named `"auto"`, `"high"` or `"low"`, or `std::nullopt`.
[[nodiscard]] std::optional<QualityWish> parseQualityWish(std::string_view name) noexcept;

/// Finds the best quality at which the picture moves smoothly, at 60 frames a second. It learns how much work the
/// device draws in time and how much is too much, and from that chooses the level for what is seen next, before the
/// first slow frame. Up it goes a level at a time, and never back to work that was too much, except to see now and then
/// whether that still holds. Where drawing less does not make frames quicker, something else holds them up, and it goes
/// back to the level it came from.
class QualityKeeper final {
public:
    /// How many levels there are.
    static constexpr std::size_t LEVELS = 6;

    /// How much work a frame is at each level, in any unit.
    using Works = std::array<float, LEVELS>;

    /// Starts at the level `first`, or the highest there is.
    explicit QualityKeeper(std::size_t first) noexcept;

    /// Keeps to the levels of `wish` from now on, and starts from the highest of them unless it is `QualityWish::AUTO`.
    /// `QualityWish::HIGH` lifts the cap.
    void choose(QualityWish wish) noexcept;

    /// Draws at the level `level`, however slow that is, until the next `choose`.
    void hold(std::size_t level) noexcept;

    /// Never goes above the level `highest` until the highest levels are wished for.
    void cap(std::size_t highest) noexcept;

    /// Takes how much work the frames are from now on. Returns whether the level has changed.
    bool expect(const Works& works) noexcept;

    /// Takes a frame that came `seconds` after the one before. Frames in which the program was `busy` with something
    /// other than drawing do not count. Returns whether the level has changed.
    bool advance(float seconds, bool busy) noexcept;

    /// The level drawn at, from 0 to `LEVELS` - 1.
    [[nodiscard]] std::size_t index() const noexcept;
    [[nodiscard]] const QualityLevel& level() const noexcept;

    /// What the level `index` draws.
    [[nodiscard]] static const QualityLevel& levelAt(std::size_t index) noexcept;

private:
    /// Where the keeper came from when it went down because frames were slow, until they come quicker.
    struct Descent {
        std::size_t m_level = 0;
        float m_average = 0.0f;
        float m_work = 0.0f;
    };

    [[nodiscard]] std::size_t lowest() const noexcept;
    [[nodiscard]] std::size_t highest() const noexcept;
    /// The highest level that is at most `work`, or the lowest there is.
    [[nodiscard]] std::size_t levelFor(float work) const noexcept;
    /// The average time of a frame above which the level is too slow.
    [[nodiscard]] float slow() const noexcept;
    void move(std::size_t level) noexcept;
    void forget() noexcept;
    bool descend(float average) noexcept;
    bool climb(float seconds) noexcept;

    QualityWish m_wish = QualityWish::AUTO;
    std::optional<std::size_t> m_heldLevel{};
    std::size_t m_level = 0;
    std::size_t m_cap = LEVELS - 1;
    Works m_works{1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f};
    /// The most work that came in time, and the least that did not.
    float m_managed = 0.0f;
    float m_failed = std::numeric_limits<float>::infinity();
    std::optional<Descent> m_descent{};
    /// The time of a frame that something other than drawing holds it to, or 0.
    float m_pace = 0.0f;
    float m_sum = 0.0f;
    float m_longest = 0.0f;
    int m_frames = 0;
    int m_calm = 0;
    int m_late = 0;
    /// For how long all has been well at the best level there is, and after how long more is tried.
    float m_well = 0.0f;
    float m_patience = 0.0f;
};

}  // namespace MakersDozen::CharacterCreator
