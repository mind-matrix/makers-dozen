#include "QualityKeeper.h"

#include <algorithm>
#include <array>
#include <utility>

namespace MakersDozen::CharacterCreator {

namespace {

constexpr std::array<QualityLevel, QualityKeeper::LEVELS> QUALITIES{{
    {.m_scale = 0.34f, .m_hair = 0.25f},
    {.m_scale = 0.45f, .m_hair = 0.40f},
    {.m_scale = 0.58f, .m_hair = 0.55f},
    {.m_scale = 0.72f, .m_hair = 0.70f},
    {.m_scale = 0.86f, .m_hair = 0.85f},
    {.m_scale = 1.00f, .m_hair = 1.00f},
}};
constexpr std::size_t HIGHEST_LOW = 1;
constexpr std::size_t LOWEST_HIGH = QualityKeeper::LEVELS / 2;
/// Frames are judged by their average time without the longest one, which something else may have held up. That takes
/// so many frames over so long, in seconds, or fewer of them when they take very long.
constexpr int FEWEST_FRAMES = 12;
constexpr float SHORTEST_LOOK = 0.7f;
constexpr int FEWEST_LONG_FRAMES = 4;
constexpr float LONGEST_LOOK = 1.5f;
/// The average time of a frame above which a level is too slow. Up to the level `COARSE` the picture is so coarse that
/// 30 frames a second are better than going down another one.
constexpr float SLOW = 0.027f;
constexpr float SLOW_WHEN_COARSE = 0.037f;
constexpr std::size_t COARSE = 2;
/// The average time below which there is time to spare.
constexpr float QUICK = 0.0185f;
/// How many looks in a row must have been quick before the next level is tried.
constexpr int CALM_LOOKS = 4;
/// How many frames after a change still show what changing cost.
constexpr int UNSETTLED_FRAMES = 4;

}  // namespace

std::optional<QualityWish> parseQualityWish(std::string_view name) noexcept {
    constexpr std::array<std::pair<std::string_view, QualityWish>, 3> WISHES{
        {{"auto", QualityWish::AUTO}, {"high", QualityWish::HIGH}, {"low", QualityWish::LOW}}};
    const auto wish = std::ranges::find(WISHES, name, &std::pair<std::string_view, QualityWish>::first);
    return wish == WISHES.end() ? std::nullopt : std::optional(wish->second);
}

QualityKeeper::QualityKeeper(std::size_t first) noexcept : m_level(std::min(first, LEVELS - 1)) {
}

std::size_t QualityKeeper::lowest() const noexcept {
    return std::min(m_wish == QualityWish::HIGH ? LOWEST_HIGH : 0, m_cap);
}

std::size_t QualityKeeper::highest() const noexcept {
    return std::min(m_wish == QualityWish::LOW ? HIGHEST_LOW : LEVELS - 1, m_cap);
}

void QualityKeeper::move(std::size_t level) noexcept {
    m_level = level;
    m_sum = 0.0f;
    m_longest = 0.0f;
    m_frames = -UNSETTLED_FRAMES;
    m_calm = 0;
}

void QualityKeeper::choose(QualityWish wish) noexcept {
    m_wish = wish;
    m_tooHigh = LEVELS;
    move(wish == QualityWish::AUTO ? std::min(m_level, highest()) : highest());
}

void QualityKeeper::cap(std::size_t highest) noexcept {
    m_cap = std::min(highest, LEVELS - 1);
    if (m_level > m_cap) {
        move(m_cap);
    }
}

void QualityKeeper::retry() noexcept {
    m_tooHigh = LEVELS;
    move(m_level);
}

bool QualityKeeper::advance(float seconds, bool busy) noexcept {
    if (busy || ++m_frames <= 0) {
        return false;
    }
    m_sum += seconds;
    m_longest = std::max(m_longest, seconds);
    const bool enough = (m_frames >= FEWEST_FRAMES && m_sum >= SHORTEST_LOOK) ||
                        (m_frames >= FEWEST_LONG_FRAMES && m_sum >= LONGEST_LOOK);
    if (!enough) {
        return false;
    }
    const float average = (m_sum - m_longest) / static_cast<float>(m_frames - 1);
    m_sum = 0.0f;
    m_longest = 0.0f;
    m_frames = 0;
    if (average > (m_level > COARSE ? SLOW : SLOW_WHEN_COARSE) && m_level > lowest()) {
        m_tooHigh = m_level;
        move(m_level - 1);
        return true;
    }
    const bool rises = m_level < highest() && m_level + 1 < m_tooHigh;
    m_calm = average < QUICK && rises ? m_calm + 1 : 0;
    if (m_calm >= CALM_LOOKS) {
        move(m_level + 1);
        return true;
    }
    return false;
}

std::size_t QualityKeeper::index() const noexcept {
    return m_level;
}

const QualityLevel& QualityKeeper::level() const noexcept {
    return QUALITIES[m_level];
}

}  // namespace MakersDozen::CharacterCreator
