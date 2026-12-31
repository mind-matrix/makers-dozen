#include "MakersDozen/Riding/Boarding.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "Turning.h"

namespace MakersDozen::Riding {

namespace {

using Junk::Animation::Standing;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Vehicles::DriverPlace;
using Vehicles::Part;
using Vehicles::Posture;
using Vehicles::WayIn;

constexpr float QUARTER_TURN = 0.5f * std::numbers::pi_v<float>;

/// How far from the side of the vehicle its middle is, for someone who opens its door, and how far behind the handle.
constexpr float FROM_DOOR = 0.40f;
constexpr float BEHIND_HANDLE = 0.34f;
constexpr float TO_DOOR = 0.95f;
/// How far from the hinge of the open door the middle of someone stays who goes past it.
constexpr float FROM_HINGE = 0.55f;
/// How high above the ground a handle is that a hand does not keep hold of while its owner climbs in, as a share of the
/// height of the shoulders.
constexpr float HIGH_HANDLE = 0.81f;
/// How far beside a saddle, and beside the edge of a boat.
constexpr float FROM_SADDLE = 0.27f;
constexpr float FROM_BOAT = 0.42f;
/// A cycle that is wider than this at each side is climbed onto by its left peg.
constexpr float WIDE = 0.35f;
/// How far from the middle of a narrow cycle the foot is that keeps it upright while it stands.
constexpr float STANDS_BESIDE = 0.24f;
/// How much higher the rear of a saddle is than where the rider sits.
constexpr float SADDLE_RISES = 0.05f;
/// How far ahead of the seat someone stands before sitting down in a boat.
constexpr float BEFORE_SEAT = 0.30f;
constexpr float BEFORE_LOW_SEAT = 0.52f;
/// How high above the floor the hips are on a seat that counts as low.
constexpr float LOW_SEAT = 0.30f;
/// How long one step takes, and how long it may be.
constexpr float STEP_SECONDS = 0.52f;
constexpr float LONGEST_STEP = 0.55f;
/// How much the foot of a step hangs from its shin.
constexpr float STEP_HANGS = 0.4f;
/// How far above what is in its way a foot goes, and how far it is lifted at least.
constexpr float CLEARS = 0.09f;
constexpr float LIFTS_LEAST = 0.07f;

/// How bent the leg is that reaches the controls, as a share of its length, and how far the driver moves on the seat
/// for that.
constexpr float LEG_AT_PEDALS = 0.88f;
constexpr float SEAT_SLIDES = 0.09f;
/// The most that drivers lean back further to fit under a roof.
constexpr float LEANS_BACK_MORE = 0.22f;

/// How far apart the hips and feet are of someone who sits on a bench, from the middle, how far ahead of the ankles the
/// balls of the feet are, and how thick trousers are.
constexpr float SITS_APART = 0.10f;
constexpr float FEET_APART = 0.13f;
constexpr float BALL_AHEAD = 0.12f;
constexpr float TROUSERS = 0.006f;
/// How far down the thighs the hands lie, as a share of their length.
constexpr float HANDS_DOWN = 0.60f;

/// Where a hand hangs, relative to its shoulder, for the left one.
constexpr Vec3 HANGS{0.075f, -0.50f, 0.09f};
constexpr Vec3 BALANCES{0.20f, -0.40f, 0.14f};

/// The slope at `middle` of a curve through three points that neither overshoots nor has corners.
float slopeAt(float before, float after, float spanBefore, float spanAfter) {
    if (before * after <= 0.0f) {
        return 0.0f;
    }
    const float first = 2.0f * spanAfter + spanBefore;
    const float second = spanAfter + 2.0f * spanBefore;
    return (first + second) / (first / before + second / after);
}

/// The value `of` the keys at `time`, along a curve that is still at both ends and does not overshoot.
template <typename Value>
float along(std::span<const BodyKey> keys, float time, const Value& of) {
    if (time <= keys.front().m_time) {
        return of(keys.front());
    }
    if (time >= keys.back().m_time) {
        return of(keys.back());
    }
    const auto next = std::ranges::upper_bound(keys, time, {}, &BodyKey::m_time);
    const auto index = static_cast<std::size_t>(std::distance(keys.begin(), next)) - 1;
    const auto slope = [&](std::size_t at) {
        return (of(keys[at + 1]) - of(keys[at])) / (keys[at + 1].m_time - keys[at].m_time);
    };
    const auto tangent = [&](std::size_t at) {
        if (at == 0 || at + 1 == keys.size()) {
            return 0.0f;
        }
        return slopeAt(
            slope(at - 1), slope(at), keys[at].m_time - keys[at - 1].m_time, keys[at + 1].m_time - keys[at].m_time);
    };
    const float span = keys[index + 1].m_time - keys[index].m_time;
    const float t = (time - keys[index].m_time) / span;
    const float from = of(keys[index]);
    const float to = of(keys[index + 1]);
    const float rest = 1.0f - t;
    return from * (1.0f + 2.0f * t) * rest * rest + tangent(index) * span * t * rest * rest +
           to * t * t * (3.0f - 2.0f * t) - tangent(index + 1) * span * t * t * rest;
}

Vec3 aheadOf(float heading) {
    return {std::sin(heading), 0.0f, std::cos(heading)};
}

/// Whether the driver sits so low that the feet are ahead before the hips are down.
bool isLow(const DriverPlace& place) {
    return place.m_hips.y - place.m_floor < LOW_SEAT;
}

float beforeSeat(const DriverPlace& place) {
    return isLow(place) ? BEFORE_LOW_SEAT : BEFORE_SEAT;
}

/// How the driver sits.
struct Seat {
    Vec3 m_hips{};
    float m_bend = 0.0f;
    float m_kneesOut = 0.0f;
};

Seat seatOf(const DriverPlace& place, const RiderMeasures& body) {
    Seat seat{.m_hips = place.m_hips, .m_bend = -place.m_lean, .m_kneesOut = 0.10f};
    constexpr float USUAL_SITTING = 0.09f;
    seat.m_hips.y += body.m_hipsSitting - USUAL_SITTING;
    const Vec3 ahead = aheadOf(place.m_heading);
    Vec3 pedals = (place.m_feet[0].m_place + place.m_feet[1].m_place) * 0.5f;
    if (place.m_posture == Posture::CHAIR) {
        const float below = seat.m_hips.y - pedals.y - 0.10f;
        const float reach = LEG_AT_PEDALS * body.m_leg;
        const float far = std::sqrt(std::max(reach * reach - below * below, 0.0f));
        const float missing = dot(pedals - seat.m_hips, ahead) - 0.10f - far;
        seat.m_hips = seat.m_hips + ahead * std::clamp(missing, -SEAT_SLIDES, SEAT_SLIDES);
        if (place.m_wayIn == WayIn::DOOR) {
            const float room = (place.m_doorTop + 0.02f - seat.m_hips.y) / body.m_sitting;
            const float needed = std::acos(std::clamp(room, 0.0f, 1.0f));
            seat.m_bend = -std::clamp(needed, place.m_lean, place.m_lean + LEANS_BACK_MORE);
        }
    } else if (place.m_posture == Posture::SADDLE) {
        seat.m_kneesOut = 0.16f;
    } else if (place.m_posture == Posture::FLOOR) {
        seat.m_kneesOut = 0.45f;
    }
    return seat;
}

/// Writes down what happens while someone gets in.
class Planner final {
public:
    Planner(const DriverPlace& place, const RiderMeasures& body, const BoardingSpot& from) :
            m_place(place), m_body(body), m_from(from), m_seat(seatOf(place, body)) {
        m_ground = from.m_standing.m_place.y;
        m_standing = m_ground + body.m_hipsStanding;
        m_facing = place.m_heading;
        m_plan.m_kneesOut = m_seat.m_kneesOut;
        for (std::size_t side = 0; side < 2; ++side) {
            m_plan.m_feet[side].push_back({.m_place = from.m_balls[side]});
            m_plan.m_hands[side].push_back(free(side, HANGS));
        }
    }

    [[nodiscard]] BoardingPlan plan() {
        switch (m_place.m_wayIn) {
            case WayIn::DOOR:
                throughDoor();
                break;
            case WayIn::OVER_SADDLE:
                overSaddle();
                break;
            case WayIn::OVER_SIDE:
                if (m_place.m_posture == Posture::SADDLE) {
                    overSaddle();
                } else {
                    overSide();
                }
                break;
            case WayIn::LADDER:
                m_plan.m_body.push_back(seated(0.0f));
                break;
            case WayIn::FRONT:
                ontoSeat();
                break;
        }
        for (std::size_t side = 0; side < 2; ++side) {
            if (m_place.m_wayIn == WayIn::LADDER) {
                m_plan.m_hands[side] = {holding(side, 0.0f, 0.0f)};
                m_plan.m_feet[side] = {standing(side, 0.0f, 0.0f)};
            }
        }
        m_plan.m_seconds = m_plan.m_body.back().m_time;
        return m_plan;
    }

private:
    [[nodiscard]] BodyKey seated(float time) const {
        return {.m_time = time, .m_hips = m_seat.m_hips, .m_heading = m_facing, .m_bend = m_seat.m_bend};
    }

    /// A hand of `side` that is held at `place` from the shoulder, which is given for the left one.
    [[nodiscard]] Touch free(std::size_t side, const Vec3& place, float leaves = 0.0f, float arrives = 0.0f) const {
        const float outwards = side == 0 ? 1.0f : -1.0f;
        const float scale = m_body.m_arm / 0.52f;
        const Vec3 fingers = normalize(Vec3{0.05f * outwards, -0.95f, 0.30f});
        const Vec3 out = normalize(Vec3{-outwards, -0.02f * outwards, 0.0f});
        return {
            .m_leaves = leaves,
            .m_arrives = arrives,
            .m_base = Touch::Base::SHOULDER,
            .m_place = {
                .translation = Vec3{place.x * outwards, place.y, place.z} * scale,
                .rotation = palmTurned(out, fingers)}};
    }

    /// The hand of `side` at its control.
    [[nodiscard]] Touch holding(std::size_t side, float leaves, float arrives) const {
        const Vehicles::HandHold& hold = m_place.m_hands[side];
        return {
            .m_leaves = leaves,
            .m_arrives = arrives,
            .m_base = Touch::Base::PART,
            .m_part = hold.m_part,
            .m_place = palmAt(hold),
            .m_slides = hold.m_slides,
            .m_over = Vec3{0.0f, 0.06f, 0.0f},
            .m_radius = hold.m_radius,
            .m_closes = !hold.m_isFlat,
            .m_isBar = !hold.m_isFlat};
    }

    /// The foot of `side` at its place.
    [[nodiscard]] Touch standing(std::size_t side, float leaves, float arrives, const Vec3& over = {}) const {
        const Vehicles::FootHold& hold = m_place.m_feet[side];
        return {
            .m_leaves = leaves,
            .m_arrives = arrives,
            .m_base = Touch::Base::PART,
            .m_part = hold.m_part,
            .m_place = ballAt(hold),
            .m_over = over,
            .m_hangs = STEP_HANGS};
    }

    /// The foot of `side` that steps to `place` in the space of the vehicle, and points `heading` to the left of ahead.
    void step(std::size_t side, float leaves, float arrives, const Vec3& place, float heading, float lift = 0.09f) {
        m_plan.m_feet[side].push_back(
            {.m_leaves = leaves,
             .m_arrives = arrives,
             .m_base = Touch::Base::PART,
             .m_place = {.translation = place, .rotation = turnAbout(Y_AXIS, heading)},
             .m_over = {0.0f, lift, 0.0f},
             .m_hangs = STEP_HANGS});
    }

    void body(float time, const Vec3& hips, float heading, float bend, float side = 0.0f) {
        m_plan.m_body.push_back({.m_time = time, .m_hips = hips, .m_heading = heading, .m_bend = bend, .m_side = side});
    }

    /// How far someone bends whose hips are at the height `hips` to have the head under `top`.
    [[nodiscard]] float bendUnder(float top, float hips) const {
        const float room = (top - 0.06f - hips) / m_body.m_sitting;
        return std::min(std::acos(std::clamp(room, 0.0f, 1.0f)), 1.25f);
    }

    /// How far a foot has to be lifted on the way from the height `from` to `to` to get over `top`.
    [[nodiscard]] static float liftOver(float top, float from, float to) {
        return std::max(top + CLEARS - 0.5f * (from + to), LIFTS_LEAST);
    }

    void throughDoor() {
        const float side = m_place.m_side;
        const std::size_t outer = side > 0.0f ? 0 : 1;
        const std::size_t inner = 1 - outer;
        const Vec3& hips = m_seat.m_hips;
        const Vec3& start = m_from.m_standing.m_place;
        const float edge = m_place.m_edge;
        const float entry = std::min(hips.z, m_place.m_hinge - FROM_HINGE - 0.20f);
        const auto beside = [&](float out, float up, float along) { return Vec3{side * out, up, along}; };
        const float climb = m_place.m_floor - m_ground;
        const bool isHigh = climb > 0.55f;
        const float late = isHigh ? 0.55f : 0.0f;
        const float high = std::max(between(m_standing, hips.y, 0.68f), hips.y + 0.10f);

        body(0.0f, {start.x, m_standing, start.z}, m_from.m_standing.m_heading, 0.03f);
        body(0.50f, {start.x, m_standing, start.z}, m_from.m_standing.m_heading, 0.12f);
        body(1.20f, beside(edge + 0.44f, m_standing, start.z + 0.05f), side * -0.70f, 0.10f);
        body(1.85f, beside(edge + 0.21f, 0.985f * m_standing, entry + 0.20f), side * -0.12f, 0.16f);
        if (isHigh) {
            body(2.45f, beside(edge + 0.10f, m_standing + 0.5f * climb, entry + 0.20f), side * -0.05f, 0.32f);
        }
        const float ducks = bendUnder(m_place.m_doorTop, high);
        body(
            2.45f + late,
            {between(side * edge, hips.x, 0.40f), high, between(entry, hips.z, 0.5f) + 0.12f},
            side * 0.30f,
            std::max(ducks, 0.55f),
            side * 0.12f);
        body(
            2.95f + late,
            hips + Vec3{side * 0.03f, 0.0f, 0.02f},
            side * 0.26f,
            std::max(bendUnder(m_place.m_doorTop, hips.y), 0.30f));
        body(3.55f + late, hips, side * 0.05f, 0.4f * m_seat.m_bend);
        m_plan.m_body.push_back(seated(4.40f + late));

        step(inner, 0.86f, 1.18f, beside(edge + 0.36f, m_ground, start.z + 0.16f), side * -0.65f);
        step(outer, 1.18f, 1.50f, beside(edge + 0.34f, m_ground, entry + 0.16f), side * -0.35f);
        if (isHigh) {
            step(inner, 1.50f, 1.80f, beside(edge + 0.16f, m_ground, entry + 0.05f), side * -0.15f);
            step(
                outer, 1.80f, 2.20f, beside(edge + 0.03f, m_ground + 0.5f * climb, entry + 0.22f), side * -0.1f, 0.12f);
        } else {
            step(inner, 1.50f, 1.82f, beside(edge + 0.17f, m_ground, entry + 0.02f), side * -0.10f);
        }
        const float from = isHigh ? m_ground + 0.25f * climb : m_ground;
        const float over = liftOver(m_place.m_sill, from, m_place.m_feet[inner].m_place.y);
        m_plan.m_feet[inner].push_back(standing(inner, 1.95f + late, 2.62f + late, {0.0f, over, 0.0f}));
        m_plan.m_feet[outer].push_back(standing(outer, 2.85f + late, 3.50f + late, {side * 0.06f, over, 0.0f}));

        Touch handle{
            .m_leaves = 0.06f,
            .m_arrives = 0.48f,
            .m_base = Touch::Base::PART,
            .m_part = m_place.m_door,
            .m_place =
                {.translation = m_place.m_handle + Vec3{side * 0.012f, 0.0f, 0.0f},
                 .rotation = palmTurned({-side, 0.0f, 0.0f}, {0.0f, 0.35f, 1.0f})},
            .m_radius = 0.012f,
            .m_closes = true};
        Touch pull = handle;
        pull.m_leaves = 1.10f;
        pull.m_arrives = 1.95f;
        pull.m_place = {
            .translation = m_place.m_pull, .rotation = palmTurned({0.8f * side, -0.6f, 0.0f}, {0.0f, 0.15f, 1.0f})};
        pull.m_over = {side * 0.12f, 0.08f, -0.14f};
        m_plan.m_hands[outer].push_back(handle);
        if (m_place.m_handle.y - m_ground > HIGH_HANDLE * (m_body.m_hipsStanding + m_body.m_trunk)) {
            m_plan.m_hands[outer].push_back(free(outer, HANGS, 0.90f, 1.50f));
            pull.m_leaves = 2.95f + late;
            pull.m_arrives = 3.35f + late;
            pull.m_over = {};
        }
        m_plan.m_hands[outer].push_back(pull);
        m_plan.m_hands[outer].push_back(holding(outer, 3.98f + late, 4.38f + late));
        m_plan.m_hands[inner].push_back(holding(inner, 1.95f + late, 2.42f + late));

        m_plan.m_door = {
            {0.50f, 0.0f},
            {1.45f, 1.0f},
            {2.00f + late, 1.0f},
            {2.60f + late, 0.60f},
            {3.30f + late, 0.42f},
            {3.92f + late, 0.0f}};
    }

    void overSaddle() {
        const Vec3& hips = m_seat.m_hips;
        const Vec3& start = m_from.m_standing.m_place;
        const float side = m_place.m_side;
        const std::size_t near = side > 0.0f ? 0 : 1;
        const std::size_t far = 1 - near;
        const bool isWide = m_place.m_edge > WIDE;
        const float over = liftOver(m_place.m_sill + SADDLE_RISES, m_ground, m_place.m_feet[far].m_place.y);

        body(0.0f, {start.x, m_standing, start.z}, m_from.m_standing.m_heading, 0.04f);
        m_plan.m_hands[near].push_back(isWide ? holding(near, 0.35f, 0.90f) : holding(near, 0.08f, 0.50f));
        if (isWide) {
            const Vec3& peg = m_place.m_feet[near].m_place;
            const float up = std::max(hips.y + 0.22f, peg.y + 0.92f * m_body.m_hipsStanding);
            body(0.50f, {start.x - side * 0.10f, m_standing, start.z}, side * -0.15f, 0.40f);
            body(1.25f, {0.75f * peg.x, up, hips.z + 0.06f}, side * 0.12f, 0.66f, side * 0.32f);
            body(1.85f, {0.02f, hips.y + 0.12f, hips.z}, side * 0.10f, 0.35f);
            m_plan.m_feet[near].push_back(standing(near, 0.40f, 0.85f, {side * 0.05f, 0.14f, 0.0f}));
            m_plan.m_feet[far].push_back(standing(far, 0.98f, 1.95f, {0.0f, over, -0.34f}));
            m_plan.m_feet[far].back().m_out = 0.9f;
            m_plan.m_feet[far].back().m_hangs = 1.0f;
            m_plan.m_hands[far].push_back(holding(far, 0.80f, 1.35f));
            m_plan.m_body.push_back(seated(2.30f));
            m_plan.m_body.push_back(seated(2.60f));
            return;
        }
        const float up = std::max(0.985f * m_standing, hips.y + 0.05f);
        body(0.55f, {start.x - side * 0.03f, 0.995f * m_standing, start.z}, side * 0.05f, 0.30f);
        if (m_place.m_isStepThrough) {
            body(1.10f, {side * 0.14f, up, hips.z + 0.10f}, side * 0.05f, 0.22f, side * 0.10f);
        } else {
            body(1.10f, {side * 0.14f, up, hips.z + 0.05f}, side * 0.20f, 0.66f, side * 0.38f);
        }
        body(1.55f, {side * 0.03f, std::max(up - 0.02f, hips.y + 0.03f), hips.z + 0.01f}, side * 0.10f, 0.28f);
        m_plan.m_body.push_back(seated(1.95f));
        m_plan.m_body.push_back(seated(2.40f));
        if (m_place.m_isStepThrough) {
            m_plan.m_feet[far].push_back(standing(far, 0.62f, 1.30f, {0.0f, CLEARS, 0.04f}));
        } else {
            m_plan.m_feet[far].push_back(standing(far, 0.62f, 1.58f, {side * 0.02f, over, -0.44f}));
            m_plan.m_feet[far].back().m_out = 1.15f;
            m_plan.m_feet[far].back().m_hangs = 1.0f;
        }
        step(near, 1.62f, 1.95f, {side * STANDS_BESIDE, m_ground, hips.z + 0.10f}, side * 0.12f, 0.04f);
        m_plan.m_hands[far].push_back(holding(far, 0.22f, 0.80f));
    }

    void overSide() {
        const Vec3& hips = m_seat.m_hips;
        const Vec3& start = m_from.m_standing.m_place;
        const float side = m_place.m_side;
        const float floor = m_place.m_floor;
        const Vec3 ahead = aheadOf(m_place.m_heading);
        const Vec3 left = cross(Y_AXIS, ahead);
        const float before = beforeSeat(m_place);
        const Vec3 spot{hips.x + ahead.x * before, floor, hips.z + ahead.z * before};
        const float crouched = 0.90f * m_body.m_hipsStanding;
        const Vec3 aboard{side * (m_place.m_edge - 0.30f), floor, spot.z};
        const float inside = std::abs(aboard.x - spot.x);
        const int steps = 2 + static_cast<int>(std::ceil(std::max(inside - 0.12f, 0.0f) / LONGEST_STEP));

        body(0.0f, {start.x, m_standing, start.z}, m_from.m_standing.m_heading, 0.04f);
        float turned = std::remainder(m_place.m_heading - m_from.m_standing.m_heading, 4.0f * QUARTER_TURN);
        turned = turned < -3.0f ? turned + 4.0f * QUARTER_TURN : turned;
        const float heading = m_from.m_standing.m_heading;
        m_facing = heading + turned;
        std::size_t foot = turned >= 0.0f ? 1 : 0;
        float time = 0.15f;
        for (int index = 0; index < steps; ++index) {
            const float share = static_cast<float>(index) / static_cast<float>(steps - 1);
            const float next = heading + turned * std::min(share + 0.35f, 1.0f);
            const Vec3 middle = lerp(aboard, spot, std::min(share * 1.15f, 1.0f));
            const Vec3 aside = cross(Y_AXIS, aheadOf(next)) * (foot == 0 ? 0.10f : -0.10f);
            const bool crosses = index < 2;
            const bool isLast = index + 2 >= steps;
            const Vec3 place = isLast ? spot + left * (foot == 0 ? 0.11f : -0.11f) : middle + aside;
            step(
                foot,
                time,
                time + STEP_SECONDS,
                place,
                isLast ? m_facing : next,
                crosses ? liftOver(m_place.m_sill, m_ground, floor) : LIFTS_LEAST);
            const float arrives = time + 0.80f * STEP_SECONDS;
            const Vec3 way = index == 0 ? lerp(Vec3{start.x, m_ground, start.z}, middle, 0.45f) : middle;
            const float up = index == 0 ? between(m_standing, floor + crouched, 0.35f) : floor + crouched;
            body(arrives, {way.x, up, way.z}, next, 0.30f);
            foot = 1 - foot;
            time += STEP_SECONDS + 0.06f;
        }
        for (std::size_t hand = 0; hand < 2; ++hand) {
            m_plan.m_hands[hand].push_back(free(hand, BALANCES, 0.1f, 0.6f));
        }
        const float sits = time + 0.10f;
        body(sits + 0.38f, lerp(spot, hips, 0.62f) + Y_AXIS * (0.45f * (floor + crouched - hips.y)), m_facing, 0.62f);
        body(sits + 0.80f, hips, m_facing, 0.35f);
        m_plan.m_body.push_back(seated(sits + 1.70f));
        for (std::size_t limb = 0; limb < 2; ++limb) {
            const float after = 0.18f * static_cast<float>(limb);
            const float feet = sits + (isLow(m_place) ? 0.12f + 0.40f * static_cast<float>(limb) : 0.75f + after);
            m_plan.m_feet[limb].push_back(standing(limb, feet, feet + 0.40f, {0.0f, LIFTS_LEAST, 0.0f}));
            m_plan.m_hands[limb].push_back(holding(limb, sits + 0.80f + after, sits + 1.40f + after));
        }
    }

    void ontoSeat() {
        const Vec3& hips = m_seat.m_hips;
        const Vec3& start = m_from.m_standing.m_place;
        const float heading = m_from.m_standing.m_heading;
        const auto onTheWay = [&](float back, float down) {
            return Vec3{
                between(start.x, hips.x, back), between(m_standing, hips.y, down), between(start.z, hips.z, back)};
        };
        body(0.0f, {start.x, m_standing, start.z}, heading, 0.03f);
        body(0.45f, onTheWay(0.22f, 0.10f), 0.6f * heading, 0.38f);
        body(0.90f, onTheWay(0.74f, 0.56f), 0.2f * heading, 0.70f);
        body(1.35f, hips, 0.0f, 0.56f);
        m_plan.m_body.push_back(seated(2.20f));
        for (std::size_t side = 0; side < 2; ++side) {
            const float after = 0.07f * static_cast<float>(side);
            m_plan.m_hands[side].push_back(holding(side, 0.30f + after, 1.10f + after));
            m_plan.m_feet[side].push_back(
                standing(side, 1.50f + 5.0f * after, 1.80f + 5.0f * after, {0.0f, 0.025f, 0.0f}));
        }
    }

    const DriverPlace& m_place;
    const RiderMeasures& m_body;
    const BoardingSpot& m_from;
    Seat m_seat;
    float m_ground = 0.0f;
    float m_standing = 0.0f;
    /// The heading of the hips once seated, without full turns on the way there.
    float m_facing = 0.0f;
    BoardingPlan m_plan;
};

}  // namespace

BodyKey BoardingPlan::bodyAt(float time) const {
    const auto at = [&](const auto& of) { return along(m_body, time, of); };
    return {
        .m_time = time,
        .m_hips =
            {at([](const BodyKey& key) { return key.m_hips.x; }),
             at([](const BodyKey& key) { return key.m_hips.y; }),
             at([](const BodyKey& key) { return key.m_hips.z; })},
        .m_heading = at([](const BodyKey& key) { return key.m_heading; }),
        .m_bend = at([](const BodyKey& key) { return key.m_bend; }),
        .m_side = at([](const BodyKey& key) { return key.m_side; })};
}

float BoardingPlan::doorAt(float time) const {
    if (m_door.empty() || time <= m_door.front().m_time) {
        return 0.0f;
    }
    const auto next = std::ranges::upper_bound(m_door, time, {}, &DoorKey::m_time);
    if (next == m_door.end()) {
        return m_door.back().m_open;
    }
    const auto before = std::prev(next);
    return between(before->m_open, next->m_open, (time - before->m_time) / (next->m_time - before->m_time));
}

bool isStoodBeside(const DriverPlace& place) {
    return place.m_wayIn == WayIn::OVER_SADDLE && place.m_edge <= WIDE;
}

Transform palmAt(const Vehicles::HandHold& hold) {
    return {
        .translation = hold.m_place + hold.m_out * hold.m_radius,
        .rotation = palmTurned(hold.m_out * -1.0f, hold.m_fingers)};
}

Transform ballAt(const Vehicles::FootHold& hold) {
    const Vec3 toes = normalize(hold.m_toes);
    const Quat heading = turnAbout(Y_AXIS, std::atan2(toes.x, toes.z));
    return {
        .translation = hold.m_place,
        .rotation = heading * turnAbout(X_AXIS, -std::asin(std::clamp(toes.y, -1.0f, 1.0f)))};
}

DriverPlace seatPlaceOf(const RiderMeasures& body, float height) {
    constexpr float USUAL_SITTING = 0.09f;
    const float shin = body.m_leg - body.m_thigh;
    const float hips = height + body.m_hipsSitting;
    const float ankles = body.m_hipsStanding - body.m_leg;
    const float knees = std::min(ankles + shin, hips + 0.10f);
    const float rises = std::asin(std::clamp((knees - hips) / body.m_thigh, -1.0f, 1.0f));
    const float ahead = body.m_thigh * std::cos(rises);
    const float shins = std::sqrt(std::max(shin * shin - (knees - ankles) * (knees - ankles), 0.0f));
    DriverPlace place{.m_hips = {0.0f, height + USUAL_SITTING, 0.0f}, .m_lean = -0.06f, .m_wayIn = WayIn::FRONT};
    for (std::size_t side = 0; side < 2; ++side) {
        const float outwards = side == 0 ? 1.0f : -1.0f;
        const Vec3 along{0.0f, std::sin(rises), std::cos(rises)};
        const Vec3 up{0.0f, std::cos(rises), -std::sin(rises)};
        const float apart = between(SITS_APART, FEET_APART, HANDS_DOWN);
        place.m_hands[side] = {
            .m_place = Vec3{outwards * apart, hips, 0.0f} + along * (HANDS_DOWN * body.m_thigh) +
                       up * (body.m_thighFront + TROUSERS),
            .m_radius = 0.0f,
            .m_out = up,
            .m_fingers = normalize(along + Vec3{-0.25f * outwards, 0.0f, 0.0f}),
            .m_isFlat = true};
        place.m_feet[side] = {
            .m_place = {outwards * FEET_APART, 0.0f, ahead + 0.5f * shins + BALL_AHEAD},
            .m_toes = normalize(Vec3{0.12f * outwards, 0.0f, 1.0f})};
    }
    return place;
}

Standing boardingSpotOf(const DriverPlace& place, const RiderMeasures& body, float ground) {
    const float side = place.m_side;
    switch (place.m_wayIn) {
        case WayIn::DOOR:
            return {
                .m_place = {side * (place.m_edge + FROM_DOOR), ground, place.m_handle.z - BEHIND_HANDLE},
                .m_heading = -side * TO_DOOR};
        case WayIn::OVER_SADDLE:
            return {.m_place = {side * (place.m_edge + FROM_SADDLE), ground, seatOf(place, body).m_hips.z + 0.05f}};
        case WayIn::OVER_SIDE: {
            if (place.m_posture == Posture::SADDLE) {
                return {.m_place = {side * (place.m_edge + FROM_BOAT), ground, place.m_hips.z + 0.10f}};
            }
            const float along = place.m_hips.z + std::cos(place.m_heading) * beforeSeat(place);
            return {.m_place = {side * (place.m_edge + FROM_BOAT), ground, along}, .m_heading = -side * QUARTER_TURN};
        }
        case WayIn::FRONT:
            return {.m_place = {place.m_hips.x, ground, place.m_feet[0].m_place.z - BALL_AHEAD}};
        case WayIn::LADDER:
            break;
    }
    return {.m_place = {side * (place.m_edge + 0.8f), ground, place.m_hips.z}, .m_heading = -side * QUARTER_TURN};
}

BoardingPlan boardingPlanOf(const DriverPlace& place, const RiderMeasures& body, const BoardingSpot& from) {
    return Planner(place, body, from).plan();
}

}  // namespace MakersDozen::Riding
