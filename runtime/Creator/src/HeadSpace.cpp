#include "MakersDozen/Creator/HeadSpace.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <string_view>
#include <utility>

#include "Easing.h"
#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr float WHOLE = 255.0f;
constexpr float CLOTHED_BELOW = -0.15f;
constexpr float BARE_ABOVE = -0.09f;
constexpr float CLOTHED_REACH = 0.12f;
constexpr int ROUNDS = 3;

Vec3 mix(const Vec3& a, const Vec3& b, float t) {
    return a + (b - a) * t;
}

/// The grid `name` of `file` describes: its size and its least corner with its spacing.
GridBox boxOf(const ArrayFile& file, const std::string& name) {
    const std::span<const std::uint16_t> size = file.array<std::uint16_t>(name + "Size");
    const std::span<const float> place = file.array<float>(name + "Place");
    if (size.size() != 3 || place.size() != 4 || place[3] <= 0.0f) {
        return {};
    }
    return {.m_least = {place[0], place[1], place[2]}, .m_spacing = place[3], .m_size = {size[0], size[1], size[2]}};
}

}  // namespace

std::unique_ptr<HeadSpace> HeadSpace::create(const ArrayFile& file, std::size_t surfaceSize) {
    const GridBox field = boxOf(file, "skin");
    const GridBox grid = boxOf(file, "grid");
    const std::span<const std::int16_t> distances = file.array<std::int16_t>("skinDistances");
    const std::span<const std::uint16_t> followed = file.array<std::uint16_t>("gridFollowed");
    const std::span<const std::uint8_t> pulls = file.array<std::uint8_t>("gridPulls");
    const std::span<const std::int16_t> rests = file.array<std::int16_t>("gridRests");
    const std::span<const float> clothing = file.array<float>("clothing");
    const bool complete = field.count() > 0 && distances.size() == field.count() && grid.count() > 0 &&
                          std::ranges::min(grid.m_size) > 1 && followed.size() == grid.count() * FOLLOWED &&
                          pulls.size() == followed.size() && rests.size() == grid.count() * 3 && clothing.size() == 1;
    if (!complete || std::ranges::any_of(followed, [&](std::uint16_t vertex) { return vertex >= surfaceSize; })) {
        JUNK_LOG_ERROR(TAG, "createHeadSpaceFailed: reason=data");
        return nullptr;
    }
    std::unique_ptr<HeadSpace> space(new HeadSpace());
    const float step = file.scale("skinDistances");
    std::vector<float> metres(distances.size());
    std::ranges::transform(distances, metres.begin(), [&](std::int16_t distance) {
        return distance == INT16_MAX ? FAR_AWAY : static_cast<float>(distance) * step;
    });
    space->m_skin = DistanceField(field, std::move(metres));
    space->m_grid = grid;
    space->m_followed.assign(followed.begin(), followed.end());
    space->m_pulls.assign(pulls.begin(), pulls.end());
    space->m_templateClothing = clothing.front();
    const float scale = file.scale("gridRests");
    space->m_rests.reserve(grid.count());
    space->m_clothed.reserve(grid.count());
    for (std::size_t at = 0; at < grid.count(); ++at) {
        space->m_rests.push_back(
            Vec3{
                static_cast<float>(rests[at * 3]),
                static_cast<float>(rests[at * 3 + 1]),
                static_cast<float>(rests[at * 3 + 2])} *
            scale);
        const std::size_t row = static_cast<std::size_t>(grid.m_size[0]);
        const std::size_t slice = row * static_cast<std::size_t>(grid.m_size[1]);
        const Vec3 place =
            grid.m_least +
            Vec3{static_cast<float>(at % row), static_cast<float>(at % slice / row), static_cast<float>(at / slice)} *
                grid.m_spacing;
        const SurfaceDistance near = space->m_skin.at(place);
        const float clothed = (1.0f - smoothstep(CLOTHED_BELOW, BARE_ABOVE, place.y)) *
                              (1.0f - smoothstep(0.0f, CLOTHED_REACH, near.m_distance));
        space->m_clothed.push_back(near.m_outward * clothed);
    }
    space->m_shifts.resize(grid.count());
    return space;
}

void HeadSpace::fit(const BodyShape& body, float scale, float clothing) {
    m_eyes = (body.m_eyes[0].m_centre + body.m_eyes[1].m_centre) * 0.5f;
    m_scale = scale;
    const float cloth = clothing / scale - m_templateClothing;
    for (std::size_t at = 0; at < m_shifts.size(); ++at) {
        Vec3 pulled{};
        for (std::size_t pull = at * FOLLOWED; pull < (at + 1) * FOLLOWED; ++pull) {
            pulled = pulled + body.m_surface.m_positions[m_followed[pull]] * static_cast<float>(m_pulls[pull]);
        }
        m_shifts[at] = (pulled * (1.0f / WHOLE) - m_eyes) * (1.0f / scale) - m_rests[at] + m_clothed[at] * cloth;
    }
}

Vec3 HeadSpace::shift(const Vec3& place) const {
    const Vec3 inside = (place - m_grid.m_least) * (1.0f / m_grid.m_spacing);
    const std::array<float, 3> along{inside.x, inside.y, inside.z};
    std::array<int, 3> cell{};
    std::array<float, 3> past{};
    for (std::size_t axis = 0; axis < along.size(); ++axis) {
        cell[axis] = std::clamp(static_cast<int>(along[axis]), 0, m_grid.m_size[axis] - 2);
        past[axis] = std::clamp(along[axis] - static_cast<float>(cell[axis]), 0.0f, 1.0f);
    }
    const auto edge = [&](int y, int z) {
        const std::size_t at = m_grid.index(cell[0], cell[1] + y, cell[2] + z);
        return mix(m_shifts[at], m_shifts[at + 1], past[0]);
    };
    return mix(mix(edge(0, 0), edge(1, 0), past[1]), mix(edge(0, 1), edge(1, 1), past[1]), past[2]);
}

Vec3 HeadSpace::fitted(const Vec3& place) const {
    return m_eyes + (place + shift(place)) * m_scale;
}

Vec3 HeadSpace::onTemplate(const Vec3& point) const {
    const Vec3 local = (point - m_eyes) * (1.0f / m_scale);
    Vec3 place = local;
    for (int round = 0; round < ROUNDS; ++round) {
        place = local - shift(place);
    }
    return place;
}

SurfaceDistance HeadSpace::at(const Vec3& point) const {
    SurfaceDistance near = m_skin.at(onTemplate(point));
    near.m_distance = near.m_distance < FAR_AWAY ? near.m_distance * m_scale : FAR_AWAY;
    return near;
}

float HeadSpace::scale() const noexcept {
    return m_scale;
}

const DistanceField& HeadSpace::templateSkin() const noexcept {
    return m_skin;
}

float HeadSpace::templateClothing() const noexcept {
    return m_templateClothing;
}

}  // namespace MakersDozen::Creator
