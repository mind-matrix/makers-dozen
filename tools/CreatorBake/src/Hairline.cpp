#include "Hairline.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr float FAR = std::numeric_limits<float>::max();
/// Skin further than `BARE` metres from any follicle is bare, and only bare skin within `REACH` of one is looked at.
constexpr float BARE = 0.005f;
constexpr float REACH = 0.048f;

float squaredApart(const Vec3& a, const Vec3& b) {
    return dot(a - b, a - b);
}

}  // namespace

std::vector<float> hairlineDepths(std::span<const HairRoot> roots, std::span<const Vec3> skin) {
    std::vector<Vec3> bare;
    for (const Vec3& point : skin) {
        float nearest = FAR;
        for (const HairRoot& root : roots) {
            nearest = std::min(nearest, squaredApart(root.m_position, point));
        }
        if (nearest > BARE * BARE && nearest < REACH * REACH) {
            bare.push_back(point);
        }
    }
    std::vector<float> depths(roots.size(), FAR);
    for (std::size_t index = 0; index < depths.size(); ++index) {
        for (const Vec3& point : bare) {
            depths[index] = std::min(depths[index], squaredApart(roots[index].m_position, point));
        }
        depths[index] = depths[index] < FAR ? std::max(std::sqrt(depths[index]) - BARE, 0.0f) : FAR;
    }
    return depths;
}

}  // namespace MakersDozen::Creator
