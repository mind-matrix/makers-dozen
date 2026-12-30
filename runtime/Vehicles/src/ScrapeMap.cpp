#include "MakersDozen/Vehicles/ScrapeMap.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// How far the pictures of the sides reach beyond the vehicle, in metres.
constexpr float MARGIN = 0.05f;
/// How much a side must face what scrapes to be scratched, from 0 for edge on to 1 for straight on, and to be so fully.
constexpr float FACES_FROM = 0.25f;
constexpr float FACES_FULLY = 0.65f;
/// How far across its way what scrapes touches, in metres.
constexpr float NARROWEST = 0.045f;
constexpr float WIDEST = 0.17f;
/// How scratched a place is after a metre of the deepest scrape, and how dented.
constexpr float SCRATCHED_PER_METRE = 1.9f;
constexpr float DENTED_PER_METRE = 0.8f;
/// How wide the streaks of a scrape are, in metres, and how much the weakest of them has of the strongest.
constexpr float STREAK = 0.028f;
constexpr float WEAKEST_STREAK = 0.45f;
/// Not scratched, in no direction.
constexpr ScrapeMap::Texel WHOLE{128, 128, 0, 0};

/// A side of the vehicle, and where in the picture it is.
struct Side {
    /// The axis that it faces along, and whether it faces that way.
    float Vec3::*m_facing = nullptr;
    bool m_isAhead = true;
    /// The axes along the rows and the columns of the picture.
    float Vec3::*m_across = nullptr;
    float Vec3::*m_down = nullptr;
    ScrapeArea m_area{};
};

constexpr std::array<Side, 5> SIDES{{
    {&Vec3::x, true, &Vec3::z, &Vec3::y, {0, 0, 128, 64}},
    {&Vec3::x, false, &Vec3::z, &Vec3::y, {128, 0, 256, 64}},
    {&Vec3::y, true, &Vec3::z, &Vec3::x, {0, 64, 128, 128}},
    {&Vec3::z, true, &Vec3::x, &Vec3::y, {128, 64, 192, 128}},
    {&Vec3::z, false, &Vec3::x, &Vec3::y, {192, 64, 256, 128}},
}};

/// How much `side` faces the way `normal` points.
float facingOf(const Side& side, const Vec3& normal) {
    return side.m_isAhead ? normal.*side.m_facing : -normal.*side.m_facing;
}

/// A number from 0 to 1 that belongs to the streak `streak`.
float chanceOf(int streak) {
    std::uint32_t bits = static_cast<std::uint32_t>(streak) * 0x9E3779B1U;
    bits = (bits ^ (bits >> 15U)) * 0x85EBCA77U;
    return static_cast<float>((bits ^ (bits >> 13U)) >> 8U) / 16777215.0f;
}

/// How deep the streaks of a scrape cut `across` metres beside its middle.
float streaksAt(float across) {
    const float at = across / STREAK;
    const float whole = std::floor(at);
    const auto streak = static_cast<int>(whole);
    const float depth = std::lerp(chanceOf(streak), chanceOf(streak + 1), at - whole);
    return WEAKEST_STREAK + (1.0f - WEAKEST_STREAK) * depth;
}

float shareOf(std::uint8_t value) {
    return static_cast<float>(value) / 255.0f;
}

/// `share` as a texel's value, at least one step above `before` when it is more.
std::uint8_t raised(std::uint8_t before, float share) {
    const float value = std::ceil(std::clamp(share, 0.0f, 1.0f) * 255.0f - 0.25f);
    return std::max(before, static_cast<std::uint8_t>(value));
}

std::uint8_t turnedTo(std::uint8_t before, float value, float share) {
    const float mixed = std::lerp(2.0f * shareOf(before) - 1.0f, value, share);
    return static_cast<std::uint8_t>(std::lround((0.5f * mixed + 0.5f) * 255.0f));
}

}  // namespace

ScrapeMap::ScrapeMap(const VehicleFrame& frame) :
        m_corner{-frame.m_halfWidth - frame.m_flare - MARGIN, frame.m_bottom, frame.m_tail - MARGIN},
        m_size(Vec3{-m_corner.x, frame.m_roofHeight + MARGIN, frame.m_nose + MARGIN} - m_corner),
        m_texels(std::size_t{WIDTH} * HEIGHT, WHOLE),
        m_changes({0, 0, WIDTH, HEIGHT}) {
}

void ScrapeMap::scrape(const Scrape& scrape) {
    if (scrape.m_force <= 0.0f || length(scrape.m_slide) <= 0.0f) {
        return;
    }
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const float facing = facingOf(SIDES[side], scrape.m_normal);
        if (facing > FACES_FROM) {
            scrapeSide(side, scrape, std::min((facing - FACES_FROM) / (FACES_FULLY - FACES_FROM), 1.0f));
        }
    }
}

void ScrapeMap::scrapeSide(std::size_t side, const Scrape& scrape, float share) {
    const Side& seen = SIDES[side];
    const float slideX = scrape.m_slide.*seen.m_across;
    const float slideY = scrape.m_slide.*seen.m_down;
    const float way = std::hypot(slideX, slideY);
    if (way <= 1.0e-5f) {
        return;
    }
    const float alongX = slideX / way;
    const float alongY = slideY / way;
    const float half = std::clamp(scrape.m_radius, NARROWEST, WIDEST);
    const float reach = std::max(scrape.m_radius, half);
    const float columns = static_cast<float>(seen.m_area.m_lastX - seen.m_area.m_firstX);
    const float rows = static_cast<float>(seen.m_area.m_lastY - seen.m_area.m_firstY);
    const float wide = m_size.*seen.m_across / columns;
    const float high = m_size.*seen.m_down / rows;
    const float endX = scrape.m_point.*seen.m_across - m_corner.*seen.m_across;
    const float endY = scrape.m_point.*seen.m_down - m_corner.*seen.m_down;
    const auto texelOf = [](float metres, float size, float count) {
        return static_cast<std::uint32_t>(std::clamp(std::floor(metres / size), 0.0f, count));
    };
    const float edge = reach + std::max(wide, high);
    const std::uint32_t firstX = texelOf(std::min(endX, endX - slideX) - edge, wide, columns);
    const std::uint32_t lastX = texelOf(std::max(endX, endX - slideX) + edge + wide, wide, columns);
    const std::uint32_t firstY = texelOf(std::min(endY, endY - slideY) - edge, high, rows);
    const std::uint32_t lastY = texelOf(std::max(endY, endY - slideY) + edge + high, high, rows);
    const float cosine = alongX * alongX - alongY * alongY;
    const float sine = 2.0f * alongX * alongY;
    for (std::uint32_t y = firstY; y < lastY; ++y) {
        for (std::uint32_t x = firstX; x < lastX; ++x) {
            const float awayX = (static_cast<float>(x) + 0.5f) * wide - endX;
            const float awayY = (static_cast<float>(y) + 0.5f) * high - endY;
            const float along = awayX * alongX + awayY * alongY;
            const float across = awayY * alongX - awayX * alongY;
            const float outside = std::max({along, -way - along, 0.0f}) / reach;
            const float inside = 1.0f - std::hypot(outside, across / half);
            if (inside <= 0.0f) {
                continue;
            }
            const float cut = scrape.m_force * share * std::sqrt(inside);
            const float added = SCRATCHED_PER_METRE * way * cut * streaksAt(across);
            Texel& texel = m_texels[(seen.m_area.m_firstY + y) * std::size_t{WIDTH} + seen.m_area.m_firstX + x];
            const float scratched = shareOf(texel[2]);
            const float turning = std::min(added / (scratched + added), 1.0f);
            texel[0] = turnedTo(texel[0], cosine, turning);
            texel[1] = turnedTo(texel[1], sine, turning);
            texel[2] = raised(texel[2], scratched + (1.0f - scratched) * std::min(added, 1.0f));
            const float dented = shareOf(texel[3]);
            const float deeper = DENTED_PER_METRE * way * cut * inside;
            texel[3] = raised(texel[3], dented + (1.0f - dented) * std::min(deeper, 1.0f));
        }
    }
    if (firstX < lastX && firstY < lastY) {
        markChanged(
            {seen.m_area.m_firstX + firstX,
             seen.m_area.m_firstY + firstY,
             seen.m_area.m_firstX + lastX,
             seen.m_area.m_firstY + lastY});
        m_isScraped = true;
    }
}

void ScrapeMap::markChanged(const ScrapeArea& area) noexcept {
    const ScrapeArea& before = m_changes.value_or(area);
    m_changes = {
        std::min(before.m_firstX, area.m_firstX),
        std::min(before.m_firstY, area.m_firstY),
        std::max(before.m_lastX, area.m_lastX),
        std::max(before.m_lastY, area.m_lastY)};
}

void ScrapeMap::repair() {
    if (std::exchange(m_isScraped, false)) {
        std::ranges::fill(m_texels, WHOLE);
        m_changes = {0, 0, WIDTH, HEIGHT};
    }
}

float ScrapeMap::at(const Vec3& point, const Vec3& normal) const {
    const auto side = std::ranges::max_element(SIDES, {}, [&](const Side& other) { return facingOf(other, normal); });
    const Vec3 place = point - m_corner;
    const auto texelAt = [](float share, std::uint32_t first, std::uint32_t last) {
        const float count = static_cast<float>(last - first);
        return first + static_cast<std::uint32_t>(std::clamp(share * count, 0.0f, count - 1.0f));
    };
    const std::uint32_t x =
        texelAt(place.*side->m_across / m_size.*side->m_across, side->m_area.m_firstX, side->m_area.m_lastX);
    const std::uint32_t y =
        texelAt(place.*side->m_down / m_size.*side->m_down, side->m_area.m_firstY, side->m_area.m_lastY);
    return shareOf(m_texels[y * std::size_t{WIDTH} + x][2]);
}

bool ScrapeMap::isScraped() const noexcept {
    return m_isScraped;
}

std::span<const ScrapeMap::Texel> ScrapeMap::texels() const noexcept {
    return m_texels;
}

std::optional<ScrapeArea> ScrapeMap::takeChanges() noexcept {
    return std::exchange(m_changes, std::nullopt);
}

}  // namespace MakersDozen::Vehicles
