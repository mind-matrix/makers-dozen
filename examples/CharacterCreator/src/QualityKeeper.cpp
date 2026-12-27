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
constexpr std::size_t LOWEST_HIGH = QualityKeeper::LEVELS - 2;
/// Frames are judged by their average time without the longest one, which something else may have held up. That takes
/// so many frames over so long, in seconds.
constexpr int FEWEST_FRAMES = 6;
constexpr float SHORTEST_LOOK = 0.25f;
/// The time of a frame to hold, and the average time above which a level is too slow. Up to the level `COARSE` the
/// picture is so coarse that 30 frames a second are better than going down another one.
constexpr float TARGET = 1.0f / 60.0f;
constexpr float SLOW = 0.0185f;
constexpr float SLOW_WHEN_COARSE = 0.037f;
constexpr std::size_t COARSE = 1;
/// The average time above which one look is enough to go down, rather than two in a row.
constexpr float VERY_SLOW = 0.022f;
/// The average time below which frames come in time.
constexpr float QUICK = 0.0176f;
/// How many looks in a row must have been quick before a level is tried that is more work than any before.
constexpr int CALM_LOOKS = 3;
/// How many frames after a change still show what changing cost.
constexpr int UNSETTLED_FRAMES = 4;
/// How much more work than any before a new view may be, how far below work that was too much the levels stay, and what
/// share of it is aimed at when going down.
constexpr float DARING = 1.35f;
constexpr float SAFE = 0.95f;
constexpr float AIM = 0.92f;
/// Drawing is not what holds frames up when they take at least the share `NO_BETTER` of the time at less than the share
/// `FAR_LESS` of the work.
constexpr float NO_BETTER = 0.92f;
constexpr float FAR_LESS = 0.4f;
/// How long all is well before work that was too much is tried again, in seconds, how much longer each time, and by how
/// much what counts as too much rises then.
constexpr float FIRST_PATIENCE = 40.0f;
constexpr float MORE_PATIENCE = 3.0f;
constexpr float RELENTING = 1.2f;

}  // namespace

std::optional<QualityWish> parseQualityWish(std::string_view name) noexcept {
    constexpr std::array<std::pair<std::string_view, QualityWish>, 3> WISHES{
        {{"auto", QualityWish::AUTO}, {"high", QualityWish::HIGH}, {"low", QualityWish::LOW}}};
    const auto wish = std::ranges::find(WISHES, name, &std::pair<std::string_view, QualityWish>::first);
    return wish == WISHES.end() ? std::nullopt : std::optional(wish->second);
}

QualityKeeper::QualityKeeper(std::size_t first) noexcept :
        m_level(std::min(first, LEVELS - 1)), m_patience(FIRST_PATIENCE) {
}

std::size_t QualityKeeper::lowest() const noexcept {
    return m_heldLevel.value_or(std::min(m_wish == QualityWish::HIGH ? LOWEST_HIGH : 0, m_cap));
}

std::size_t QualityKeeper::highest() const noexcept {
    return m_heldLevel.value_or(std::min(m_wish == QualityWish::LOW ? HIGHEST_LOW : LEVELS - 1, m_cap));
}

std::size_t QualityKeeper::levelFor(float work) const noexcept {
    std::size_t level = highest();
    while (level > lowest() && m_works[level] > work) {
        --level;
    }
    return level;
}

float QualityKeeper::slow() const noexcept {
    return std::max(m_level > COARSE || m_descent.has_value() ? SLOW : SLOW_WHEN_COARSE, m_pace * SLOW / TARGET);
}

void QualityKeeper::move(std::size_t level) noexcept {
    m_level = level;
    m_sum = 0.0f;
    m_longest = 0.0f;
    m_frames = -UNSETTLED_FRAMES;
    m_calm = 0;
    m_late = 0;
    m_well = 0.0f;
}

void QualityKeeper::forget() noexcept {
    m_managed = 0.0f;
    m_failed = std::numeric_limits<float>::infinity();
    m_descent.reset();
    m_pace = 0.0f;
    m_patience = FIRST_PATIENCE;
}

void QualityKeeper::choose(QualityWish wish) noexcept {
    m_wish = wish;
    m_heldLevel.reset();
    if (wish == QualityWish::HIGH) {
        m_cap = LEVELS - 1;
    }
    forget();
    move(wish == QualityWish::AUTO ? std::min(m_level, highest()) : highest());
}

void QualityKeeper::hold(std::size_t level) noexcept {
    m_heldLevel = std::min(level, LEVELS - 1);
    forget();
    move(*m_heldLevel);
}

void QualityKeeper::cap(std::size_t highest) noexcept {
    m_cap = std::min(highest, LEVELS - 1);
    if (m_level > this->highest()) {
        move(this->highest());
    }
}

bool QualityKeeper::expect(const Works& works) noexcept {
    m_works = works;
    const float most = m_managed > 0.0f ? std::min(m_failed * SAFE, m_managed * DARING) : m_failed * SAFE;
    const std::size_t level = levelFor(most);
    if (level >= m_level) {
        return false;
    }
    m_descent.reset();
    move(level);
    return true;
}

bool QualityKeeper::descend(float average) noexcept {
    const float work = m_works[m_level];
    if (m_descent.has_value() && (work <= m_descent->m_work * FAR_LESS || m_level == lowest())) {
        const std::size_t before = m_descent->m_level;
        forget();
        m_pace = average;
        move(before);
        return true;
    }
    if (m_level == lowest()) {
        return false;
    }
    m_failed = std::min(m_failed, work);
    m_managed = std::min(m_managed, work * AIM);
    if (!m_descent.has_value()) {
        m_descent = Descent{.m_level = m_level, .m_average = average, .m_work = work};
    }
    move(std::min(levelFor(work * AIM * std::min(TARGET / average, 1.0f)), m_level - 1));
    return true;
}

bool QualityKeeper::climb(float seconds) noexcept {
    m_descent.reset();
    ++m_calm;
    if (m_level == highest()) {
        return false;
    }
    const float next = m_works[m_level + 1];
    if (next > m_failed * SAFE) {
        m_well += seconds;
        if (m_well >= m_patience) {
            m_well = 0.0f;
            m_patience *= MORE_PATIENCE;
            m_failed *= RELENTING;
        }
        return false;
    }
    if (next > m_managed && m_calm < CALM_LOOKS) {
        return false;
    }
    move(m_level + 1);
    return true;
}

bool QualityKeeper::advance(float seconds, bool busy) noexcept {
    if (busy || ++m_frames <= 0) {
        return false;
    }
    m_sum += seconds;
    m_longest = std::max(m_longest, seconds);
    if (m_frames < FEWEST_FRAMES || m_sum < SHORTEST_LOOK) {
        return false;
    }
    const float looked = m_sum;
    const float average = (m_sum - m_longest) / static_cast<float>(m_frames - 1);
    m_sum = 0.0f;
    m_longest = 0.0f;
    m_frames = 0;
    if (m_descent.has_value() && average < m_descent->m_average * NO_BETTER) {
        m_descent.reset();
    }
    if (average < m_pace * NO_BETTER) {
        m_pace = 0.0f;
    }
    if (average > slow()) {
        m_calm = 0;
        return (average > std::max(VERY_SLOW, slow()) || ++m_late > 1) && descend(average);
    }
    m_late = 0;
    const bool isQuick = average <= std::max(QUICK, m_pace * QUICK / TARGET);
    if (isQuick) {
        m_managed = std::max(m_managed, m_works[m_level]);
    }
    if (isQuick || (m_level < COARSE && average <= SLOW_WHEN_COARSE)) {
        return climb(looked);
    }
    m_calm = 0;
    return false;
}

std::size_t QualityKeeper::index() const noexcept {
    return m_level;
}

const QualityLevel& QualityKeeper::level() const noexcept {
    return levelAt(m_level);
}

const QualityLevel& QualityKeeper::levelAt(std::size_t index) noexcept {
    return QUALITIES[index];
}

}  // namespace MakersDozen::CharacterCreator
