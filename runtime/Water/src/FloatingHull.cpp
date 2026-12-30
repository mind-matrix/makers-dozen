#include "MakersDozen/Water/FloatingHull.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>

#include "MakersDozen/Water/BodyMotion.h"
#include "MakersDozen/Water/Foil.h"

namespace MakersDozen::Water {

namespace Physics = Junk::Physics;
using Junk::Core::Vec3;

namespace {

constexpr float GRAVITY = 9.81f;
/// How much larger a steep piece of the bottom counts at most than it looks from above.
constexpr float STEEPEST = 3.0f;
/// How much of the push the water takes back where the bottom moves away from it.
constexpr float SUCTION = 0.15f;
/// The most that the water pushes against a single piece of the bottom as it slams into a wave, against the weight of
/// the whole hull.
constexpr float HARDEST_SLAM = 0.35f;
/// How deep a piece of the bottom is before all of it counts as wet, in metres.
constexpr float WETTING = 0.04f;
/// How much of its height a column that lies on its side spans at least.
constexpr float FLATTEST = 0.08f;
/// The speed in metres a second below which a hull leaves no foam, and that at which it leaves the most.
constexpr float FOAMS_FROM = 1.2f;
constexpr float FOAMS_MOST = 9.0f;
/// How quickly the water around a hull turns to foam at most, in one over seconds, and how much of what the hull
/// presses aside shows as a wave.
constexpr float FOAMING = 7.0f;
constexpr float HEAPING = 0.35f;
constexpr float LEAST_REACH = 0.55f;
/// The speed in metres a second below which a hull throws up no spray, and that at which it throws up the most. The
/// same for how fast its bottom runs into the water.
constexpr float SPRAYS_FROM = 3.5f;
constexpr float SPRAYS_MOST = 14.0f;
constexpr float STRIKES_FROM = 0.2f;
constexpr float STRIKES_MOST = 2.4f;
/// How many puffs each piece of the bottom throws up at most in a second, and how large they are, in metres.
constexpr float SPRAYING = 90.0f;
constexpr float PUFF = 0.075f;
/// How much of the speed of the hull the spray keeps, and how fast it flies to the side and upwards for each metre a
/// second that the bottom runs into the water.
constexpr float DRAGGED = 0.62f;
constexpr float SPRAYS_ASIDE = 1.15f;
constexpr float SPRAYS_UP = 0.75f;
/// How far along the hull the columns are that share its side, in metres.
constexpr float SAME_PLACE = 0.1f;

float shareAt(float value, float none, float full) {
    return std::clamp((value - none) / (full - none), 0.0f, 1.0f);
}

/// The part of a column that is under water: its share of the height, and how far along the column its middle is.
struct Dipped {
    float m_share = 0.0f;
    float m_middle = 0.0f;
};

Dipped dippedOf(float foot, float top, float water, float height) {
    const float least = FLATTEST * height;
    if (top >= foot) {
        const float share = shareAt(water, foot, std::max(top, foot + least));
        return {.m_share = share, .m_middle = 0.5f * share};
    }
    const float share = shareAt(water, top, std::max(foot, top + least));
    return {.m_share = share, .m_middle = 1.0f - 0.5f * share};
}

}  // namespace

FloatingHull::FloatingHull(std::vector<HullColumn> columns, const HullNature& nature) :
        m_columns(std::move(columns)), m_nature(nature) {
    for (const HullColumn& column : m_columns) {
        float side = 0.0f;
        for (const HullColumn& other : m_columns) {
            if (std::abs(other.m_foot.z - column.m_foot.z) < SAME_PLACE) {
                side = std::max(side, std::abs(other.m_foot.x));
            }
        }
        m_sides.push_back(side);
    }
}

Floating FloatingHull::push(Physics::PhysicsWorld& world, Physics::BodyId body, const Lake& lake) const {
    const BodyMotion motion = BodyMotion::of(world, body);
    const Vec3 up = motion.along({0.0f, 1.0f, 0.0f});
    const float weight = world.mass(body).value_or(0.0f) * GRAVITY;
    Floating floating;
    float whole = 0.0f;
    for (const HullColumn& column : m_columns) {
        whole += column.m_area * column.m_height;
        const Vec3 foot = motion.at(column.m_foot);
        const Vec3 top = foot + up * column.m_height;
        const WavePoint surface = lake.at(foot.x, foot.z);
        const Dipped dipped = dippedOf(foot.y, top.y, surface.m_height, column.m_height);
        if (dipped.m_share <= 0.0f) {
            continue;
        }
        const float volume = column.m_area * column.m_height * dipped.m_share;
        floating.m_volume += volume;
        const Vec3 middle = foot + up * (column.m_height * dipped.m_middle);
        const Vec3 swinging = motion.velocityAt(middle) - Vec3{0.0f, surface.m_rise, 0.0f};
        const float lifting =
            WATER_DENSITY * GRAVITY * volume - m_nature.m_calming * column.m_area * dipped.m_share * swinging.y;
        world.addForceAt(body, {0.0f, lifting, 0.0f}, middle);

        const float wet = shareAt(surface.m_height - foot.y, 0.0f, WETTING);
        const Vec3 passing = motion.velocityAt(foot) - Vec3{0.0f, surface.m_rise, 0.0f};
        const float speed = length(passing);
        if (wet <= 0.0f || speed <= 0.0f) {
            continue;
        }
        const Vec3 normal = motion.along(column.m_normal);
        const float area = column.m_area * std::min(1.0f / std::max(std::abs(column.m_normal.y), 0.1f), STEEPEST) * wet;
        const float into = dot(passing, normal);
        const float push = WATER_DENSITY * area * m_nature.m_lift * (into > 0.0f ? 1.0f : SUCTION) * into * speed;
        const float rubbing = WATER_DENSITY * area * 0.5f * m_nature.m_friction * speed;
        const Vec3 force = normal * std::min(push, HARDEST_SLAM * weight) + (passing - normal * into) * rubbing;
        world.addForceAt(body, force * -1.0f, foot);
    }
    floating.m_share = whole > 0.0f ? floating.m_volume / whole : 0.0f;
    if (floating.m_share > 0.0f) {
        const Vec3 level{motion.m_velocity.x, 0.0f, motion.m_velocity.z};
        const float speed = length(level);
        const float ratio = speed / m_nature.m_waveSpeed;
        const float grown = ratio * ratio * ratio * ratio * ratio;
        if (speed > 0.0f) {
            world.addForce(
                body, level * (-2.0f * m_nature.m_waves * weight * grown / ((1.0f + grown * grown) * speed)));
        }
    }
    return floating;
}

void FloatingHull::stir(const Physics::PhysicsWorld& world, Physics::BodyId body, Lake& lake, float seconds) const {
    const BodyMotion motion = BodyMotion::of(world, body);
    for (std::size_t index = 0; index < m_columns.size(); ++index) {
        const HullColumn& column = m_columns[index];
        const Vec3 foot = motion.at(column.m_foot);
        const float depth = lake.at(foot.x, foot.z).m_height - foot.y;
        if (depth <= 0.0f || depth > 2.0f * column.m_height) {
            continue;
        }
        const Vec3 velocity = motion.velocityAt(foot);
        const float into = dot(velocity, motion.along(column.m_normal));
        const float reach = std::max(std::sqrt(column.m_area), LEAST_REACH);
        const float spread = 0.5f * std::numbers::pi_v<float> * reach * reach;
        const float lift = HEAPING * into * column.m_area * seconds / spread;
        const float foam = FOAMING * seconds * shareAt(length(velocity), FOAMS_FROM, FOAMS_MOST) *
                           shareAt(into, 0.0f, 0.25f * FOAMS_MOST);
        lake.wakes().push(foot, reach, lift, foam);
        const float sprayed = SPRAYING * seconds * shareAt(length(velocity), SPRAYS_FROM, SPRAYS_MOST) *
                              shareAt(into, STRIKES_FROM, STRIKES_MOST);
        if (sprayed > 0.0f) {
            const float aside = std::copysign(1.0f, column.m_foot.x);
            const Vec3 edge = motion.at({aside * m_sides[index], column.m_foot.y, column.m_foot.z});
            const Vec3 flying = velocity * DRAGGED + motion.along({aside, 0.0f, 0.0f}) * (SPRAYS_ASIDE * into) +
                                Vec3{0.0f, SPRAYS_UP * into, 0.0f};
            lake.spray().toss({edge.x, foot.y + depth, edge.z}, flying, PUFF, sprayed);
        }
    }
}

const std::vector<HullColumn>& FloatingHull::columns() const noexcept {
    return m_columns;
}

float FloatingHull::waterlineFor(float mass) const {
    float low = 0.0f;
    float high = 0.0f;
    for (const HullColumn& column : m_columns) {
        low = std::min(low, column.m_foot.y);
        high = std::max(high, column.m_foot.y + column.m_height);
    }
    constexpr int HALVINGS = 24;
    for (int halving = 0; halving < HALVINGS; ++halving) {
        const float level = 0.5f * (low + high);
        float carried = 0.0f;
        for (const HullColumn& column : m_columns) {
            carried += WATER_DENSITY * column.m_area * std::clamp(level - column.m_foot.y, 0.0f, column.m_height);
        }
        (carried < mass ? low : high) = level;
    }
    return high;
}

}  // namespace MakersDozen::Water
