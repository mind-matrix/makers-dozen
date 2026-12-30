#include "Afloat.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Water/Foil.h"

namespace MakersDozen::Driving {

using Junk::Core::Vec3;

namespace {

/// How the water resists something that is no boat.
constexpr Water::HullNature BLUNT{
    .m_lift = 0.5f,
    .m_friction = 0.05f,
    .m_calming = 650.0f,
    .m_waves = 0.10f,
    .m_waveSpeed = 1.2f};
/// How far from its middle the columns of a box are, against half its width and its length, so that it rights itself as
/// the whole box does.
constexpr float COLUMN_OUT = 0.577f;
/// The lowest box, in metres.
constexpr float LOWEST = 0.05f;

}  // namespace

std::vector<Water::HullColumn> columnsOf(const Vehicles::BoatMeasures& boat) {
    std::vector<Water::HullColumn> columns;
    columns.reserve(boat.m_patches.size());
    for (const Vehicles::HullPatch& patch : boat.m_patches) {
        columns.push_back(
            {.m_foot = patch.m_middle, .m_normal = patch.m_normal, .m_area = patch.m_area, .m_height = patch.m_height});
    }
    return columns;
}

Water::FloatingHull boxAfloat(const Junk::Core::Aabb& bounds, float mass, float deep) {
    const Vec3 middle = center(bounds);
    const Vec3 half = halfExtents(bounds);
    const float height = std::max(2.0f * half.y, LOWEST);
    const float area = mass / (Water::WATER_DENSITY * height * deep);
    std::vector<Water::HullColumn> columns;
    for (const float x : {-COLUMN_OUT, COLUMN_OUT}) {
        for (const float z : {-COLUMN_OUT, COLUMN_OUT}) {
            columns.push_back(
                {.m_foot = {middle.x + x * half.x, middle.y - 0.5f * height, middle.z + z * half.z},
                 .m_area = 0.25f * area,
                 .m_height = height});
        }
    }
    return {std::move(columns), BLUNT};
}

}  // namespace MakersDozen::Driving
