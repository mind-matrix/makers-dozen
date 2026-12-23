#include "HeadMeasure.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <span>
#include <vector>

#include "MakersDozen/Creator/HeadSpace.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr float DISTANCE_STEP = 0.00005f;
constexpr float TEMPLATE_EYE_RADIUS = 0.0128f;
constexpr std::uint8_t LEAST_OCCLUSION = 60;
constexpr Vec3 LEAST{-0.30f, -0.62f, -0.36f};
constexpr Vec3 MOST{0.30f, 0.20f, 0.16f};
constexpr float SKIN_SPACING = 0.009f;
constexpr float GRID_SPACING = 0.03f;
constexpr float MARGIN = 0.05f;
constexpr std::size_t MARKS = 900;
constexpr float CLOSEST_SPREAD = 0.014f;
constexpr float SPREAD = 0.45f;

std::vector<bool> openSkin(const BodySpace& space) {
    std::vector<bool> open;
    for (const std::uint8_t seen : space.occlusion()) {
        open.push_back(seen > LEAST_OCCLUSION);
    }
    return open;
}

/// `body`'s surface from the middle of its eyes, at the template's scale.
std::vector<Vec3> localSkin(const BodyShape& body) {
    const Vec3 eyes = eyeMiddle(body);
    const float scale = headScale(body);
    std::vector<Vec3> local;
    for (const Vec3& position : body.m_surface.m_positions) {
        local.push_back((position - eyes) * (1.0f / scale));
    }
    return local;
}

/// Vertices of `skin` spread evenly over the part of it the grid covers.
std::vector<std::uint16_t> chooseMarks(std::span<const Vec3> skin, const std::vector<bool>& open) {
    std::vector<std::uint16_t> inside;
    for (std::size_t vertex = 0; vertex < skin.size(); ++vertex) {
        const Vec3 past = skin[vertex] - LEAST + Vec3{MARGIN, MARGIN, MARGIN};
        const Vec3 left = MOST - skin[vertex] + Vec3{MARGIN, MARGIN, MARGIN};
        if (open[vertex] && std::min({past.x, past.y, past.z, left.x, left.y, left.z}) > 0.0f) {
            inside.push_back(static_cast<std::uint16_t>(vertex));
        }
    }
    std::vector<float> distances(inside.size(), std::numeric_limits<float>::max());
    std::vector<std::uint16_t> marks;
    std::size_t next = 0;
    while (marks.size() < std::min(MARKS, inside.size())) {
        marks.push_back(inside[next]);
        const Vec3 mark = skin[inside[next]];
        for (std::size_t at = 0; at < inside.size(); ++at) {
            const Vec3 apart = skin[inside[at]] - mark;
            distances[at] = std::min(distances[at], dot(apart, apart));
        }
        next = static_cast<std::size_t>(std::ranges::max_element(distances) - distances.begin());
    }
    return marks;
}

}  // namespace

float headScale(const BodyShape& body) {
    return body.m_eyes[0].m_radius / TEMPLATE_EYE_RADIUS;
}

Vec3 eyeMiddle(const BodyShape& body) {
    return (body.m_eyes[0].m_centre + body.m_eyes[1].m_centre) * 0.5f;
}

DistanceField measureSkin(const BodySpace& space, const BodyShape& body) {
    return {localSkin(body), body.m_surface.m_normals, openSkin(space), LEAST, MOST, SKIN_SPACING};
}

void writeHeadSpace(
    const BodySpace& space,
    const BodyShape& body,
    const DistanceField& skin,
    float clothing,
    ArrayFileWriter& out) {
    const auto addBox = [&](const std::string& name, const GridBox& box) {
        const std::array<std::uint16_t, 3> size{
            static_cast<std::uint16_t>(box.m_size[0]),
            static_cast<std::uint16_t>(box.m_size[1]),
            static_cast<std::uint16_t>(box.m_size[2])};
        const std::array<float, 4> place{box.m_least.x, box.m_least.y, box.m_least.z, box.m_spacing};
        out.add<std::uint16_t>(name + "Size", size, 3);
        out.add<float>(name + "Place", place, 4);
    };
    std::vector<std::int16_t> distances;
    for (const float distance : skin.distances()) {
        const float steps = distance / DISTANCE_STEP;
        distances.push_back(
            steps >= static_cast<float>(INT16_MAX) ? INT16_MAX : static_cast<std::int16_t>(std::lround(steps)));
    }
    addBox("skin", skin.box());
    out.add<std::int16_t>("skinDistances", distances, 1, DISTANCE_STEP);

    const std::vector<Vec3> local = localSkin(body);
    const std::vector<std::uint16_t> marks = chooseMarks(local, openSkin(space));
    const Vec3 size = MOST - LEAST;
    const auto steps = [](float reach) { return static_cast<int>(std::ceil(reach / GRID_SPACING)) + 1; };
    const GridBox grid{
        .m_least = LEAST, .m_spacing = GRID_SPACING, .m_size = {steps(size.x), steps(size.y), steps(size.z)}};
    std::vector<std::uint16_t> followed;
    std::vector<std::uint8_t> pulls;
    std::vector<float> rests;
    std::vector<std::size_t> order(marks.size());
    for (int z = 0; z < grid.m_size[2]; ++z) {
        for (int y = 0; y < grid.m_size[1]; ++y) {
            for (int x = 0; x < grid.m_size[0]; ++x) {
                const Vec3 place =
                    LEAST + Vec3{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)} * GRID_SPACING;
                std::vector<float> squares;
                for (const std::uint16_t mark : marks) {
                    const Vec3 apart = local[mark] - place;
                    squares.push_back(dot(apart, apart));
                }
                std::iota(order.begin(), order.end(), std::size_t{0});
                std::ranges::partial_sort(
                    order, order.begin() + HeadSpace::FOLLOWED, {}, [&](std::size_t mark) { return squares[mark]; });
                const float closest = squares[order.front()];
                const float spread = std::max(CLOSEST_SPREAD, SPREAD * std::sqrt(closest));
                std::array<float, HeadSpace::FOLLOWED> weights{};
                float sum = 0.0f;
                for (std::size_t at = 0; at < weights.size(); ++at) {
                    weights[at] = std::exp(-(squares[order[at]] - closest) / (2.0f * spread * spread));
                    sum += weights[at];
                }
                int left = 255;
                Vec3 rest{};
                std::array<int, HeadSpace::FOLLOWED> whole{};
                for (std::size_t at = 1; at < weights.size(); ++at) {
                    whole[at] = static_cast<int>(weights[at] / sum * 255.0f);
                    left -= whole[at];
                }
                whole[0] = left;
                for (std::size_t at = 0; at < whole.size(); ++at) {
                    followed.push_back(marks[order[at]]);
                    pulls.push_back(static_cast<std::uint8_t>(whole[at]));
                    rest = rest + local[marks[order[at]]] * (static_cast<float>(whole[at]) / 255.0f);
                }
                rests.insert(rests.end(), {rest.x, rest.y, rest.z});
            }
        }
    }
    addBox("grid", grid);
    out.add<std::uint16_t>("gridFollowed", followed, HeadSpace::FOLLOWED);
    out.add<std::uint8_t>("gridPulls", pulls, HeadSpace::FOLLOWED);
    out.addQuantized<std::int16_t>("gridRests", rests, 3);
    out.add<float>("clothing", std::span(&clothing, 1), 1);
}

}  // namespace MakersDozen::Creator
