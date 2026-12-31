#include "MakersDozen/Roaming/Roamer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "Clearance.h"
#include "GlidingBody.h"
#include "Junk/Animation/MotionDatabase.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"

namespace MakersDozen::Roaming {

namespace {

using Junk::Animation::angleBetween;
using Junk::Animation::MotionDatabase;
using Junk::Animation::MotionFrame;
using Junk::Animation::MotionStretch;
using Junk::Animation::PathAnchor;
using Junk::Animation::PathPoint;
using Junk::Animation::PathWarp;
using Junk::Animation::Standing;
using Junk::Animation::Steering;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Roaming";
constexpr Vec3 Y_AXIS{0.0f, 1.0f, 0.0f};
constexpr float GRAVITY = 9.81f;
constexpr float LONGEST_STEP = 0.1f;

/// How fast people go, in leg lengths a second.
constexpr float WALKS = 1.55f;
constexpr float RUNS = 3.4f;
constexpr float CROUCHES = 1.0f;
/// How much of that sideways and backwards.
constexpr float SIDEWAYS = 0.7f;
constexpr float BACKWARDS = 0.5f;
/// How little a player asks for that counts as standing.
constexpr float STANDS = 0.1f;
/// Within how many seconds about half is made up of what the speed lacks to the one the player wants, and of a turn.
constexpr float SPEED_HALF_LIFE = 0.13f;
constexpr float HEADING_HALF_LIFE = 0.12f;
/// How much slower and faster than recorded the motion is played to keep up with the character.
constexpr float SLOWEST_PACE = 0.8f;
constexpr float FASTEST_PACE = 1.25f;
/// How fast the motion goes, in leg lengths a second, whose steps are made to fit the way of the character, and by how
/// much at most, as a share of them. Within how many seconds about half of a change of that is made.
constexpr float STRIDES_FROM = 0.35f;
constexpr float MOST_FIT = 0.6f;
constexpr float FIT_HALF_LIFE = 0.05f;

constexpr float BODY_RADIUS = 0.26f;
/// How far something is from the character, in metres, that it stands against.
constexpr float CLOSE_BY = 0.04f;
/// The highest step it goes up while walking, in metres.
constexpr float STEP = 0.36f;
/// How far somebody still falls, in metres, who has no floor under them, as over deep water.
constexpr float NO_FLOOR_FOR = 6.0f;
/// How far over its floor it is at most while it steps down, in metres.
constexpr float LOWEST_LAG = 0.7f;
/// Within how many seconds about half is noticed of how something in its way slows the character down, and how much
/// faster than it gets on, in metres a second, it tries to go.
constexpr float NOTICES = 0.07f;
constexpr float PUSHES = 0.5f;
/// How far before and behind the character its floor counts for how high it is, in metres, and at how many places.
constexpr float FLOOR_REACH = 0.3f;
constexpr int FLOOR_PLACES = 2;
/// Within how many seconds about half of a change of the slope is noticed.
constexpr float GRADE_HALF_LIFE = 0.06f;
/// How far ahead of the character its feet come down at most, in metres.
constexpr float STEPS_AHEAD = 0.65f;
/// How much longer the character takes for a metre that rises, and that falls, by one metre.
constexpr float UPHILL = 0.8f;
constexpr float DOWNHILL = 0.4f;

/// How long a jump waits until the character is close enough, in seconds.
constexpr float JUMP_WAITS = 0.7f;
/// How far something is ahead, in metres, that somebody who stands jumps over; someone who goes adds the way of a
/// second.
constexpr float CLOSE_AHEAD = 1.2f;
/// From how far away the character runs up to something, in metres.
constexpr float RUNS_UP_FROM = 1.1f;
/// How many seconds of its way and how many leg lengths before something the character jumps as well as it can.
constexpr float LAST_MOMENT = 0.25f;
constexpr float LAST_REACH = 0.55f;
/// How fast someone goes, in leg lengths a second, who leaps instead of hopping.
constexpr float LEAPS_FROM = 1.6f;
/// How far over an obstacle the soles go, and how far from it the ball of the foot comes down, in metres.
constexpr float CLEARS = 0.07f;
constexpr float KEEPS_OFF = 0.42f;
/// How far onto something the character jumps, and what is too deep to jump over.
constexpr float ONTO = 0.45f;
constexpr float DEEPEST_LEAP = 1.5f;
/// How high the character jumps over things and onto them while running and otherwise, in leg lengths.
constexpr float HIGHEST_LEAP = 1.15f;
constexpr float HIGHEST_HOP = 0.8f;
/// How high and how deep walls are that it vaults over, and how high and deep blocks are that it climbs.
constexpr float LOWEST_VAULT = 0.65f;
constexpr float HIGHEST_VAULT = 1.5f;
constexpr float DEEPEST_VAULT = 0.9f;
constexpr float LOWEST_CLIMB = 0.75f;
constexpr float HIGHEST_CLIMB = 2.4f;
constexpr float SHORTEST_TOP = 0.6f;
/// How much lower than made for a wall may be to be vaulted over, and how far back the character steps for it.
constexpr float MOST_DROP = 0.35f;
constexpr float STEPS_BACK = 0.3f;
/// How long a hand takes to get hold of something and to let go, in seconds.
constexpr float GRASPS_IN = 0.2f;
constexpr float LETS_GO_IN = 0.16f;
/// How long before an obstacle the character starts to climb it, in seconds of its way.
constexpr float CLIMBS_FROM = 0.45f;
/// How far from where it was made for the character starts to climb, in metres, and how many seconds of its way sooner.
constexpr float CLIMBS_WITHIN = 0.08f;
constexpr float CLIMBS_SOONER = 0.12f;
/// For how long it walks up to something to climb it, in seconds.
constexpr float LONGEST_APPROACH = 2.0f;
/// How much longer than recorded a jump can be, and how much higher, in metres.
constexpr float LONGEST_STRETCH = 1.7f;
constexpr float MOST_RISE = 0.6f;
/// What it costs to go one leg length a second faster or slower than recorded, to jump e times as far, and a metre
/// higher, against the difference of two poses.
constexpr float PACE_COST = 0.8f;
constexpr float LENGTH_COST = 1.5f;
constexpr float RISE_COST = 2.0f;
/// What it costs to take off a metre closer to something than it takes, and to be a metre from where the character
/// would be at that time by itself.
constexpr float CLOSER_COST = 3.0f;
constexpr float STRAY_COST = 2.0f;
/// How soon after the player wants it a jump leaves the ground, in seconds, and what each second later costs.
constexpr float SOON = 0.15f;
constexpr float WAIT_COST = 15.0f;
/// How fast the character steps back before it jumps, in metres a second.
constexpr float BACKS_UP = 0.2f;
/// How long the body takes to be thrown up and to be caught, in seconds.
constexpr float PUSH_OFF = 0.12f;
/// How long after landing the motion goes on, in seconds, if the player wants to go on.
constexpr float CATCHES_FOR = 0.12f;
/// What a jump may cost while there is time to wait for a better moment.
constexpr float FITS = 4.0f;
/// How much it counts against a recording of somebody getting up that they lie on another side than the character.
constexpr float LIES_ALIKE = 6.0f;
/// How much faster than recorded characters get up.
constexpr float RISES_AT = 1.2f;
/// How many frames after landing the player steers again.
constexpr std::uint32_t LANDS_FOR = 4;
/// How far down the floor is that the character falls to rather than stepping down, in metres.
constexpr float FALLS_FROM = 0.55f;
/// How long the feet take to take off and to land, in seconds.
constexpr float FOOTING_CHANGES = 0.08f;
constexpr float OFF_HALF_LIFE = 0.1f;
/// How far the character is pushed out of something in a step, in metres, before it is moved there gradually.
constexpr float PUSHED_FROM = 0.03f;
constexpr float JUMP_REACH = 1.3f;

float speedOf(const Vec3& velocity) {
    return std::hypot(velocity.x, velocity.z);
}

/// Whether `action` gets somebody up from the ground.
bool isRise(const Action& action) {
    return action.m_kind == ActionKind::RISE_FROM_FRONT || action.m_kind == ActionKind::RISE_FROM_BACK;
}

/// The frame of `action` after which other motion follows.
std::uint32_t endOf(const Action& action) {
    return std::min(action.m_stands + LANDS_FOR, action.m_last);
}

Vec3 wayOf(float heading) {
    return {std::sin(heading), 0.0f, std::cos(heading)};
}

float headingOf(const Vec3& way) {
    return std::atan2(way.x, way.z);
}

Vec3 turned(const Vec3& vector, float heading) {
    return rotate(Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, heading), vector);
}

/// `vector`, no longer than `longest`.
Vec3 limited(const Vec3& vector, float longest) {
    const float own = length(vector);
    return own > longest ? vector * (longest / own) : vector;
}

/// How much of an arc from 0 to 1 and back is there `share` of the way through it.
float arc(float share) {
    return 4.0f * share * (1.0f - share);
}

/// `seconds` from the start on of something that sets in within `PUSH_OFF` seconds around it.
float setsIn(float seconds) {
    const float since = std::max(seconds + 0.5f * PUSH_OFF, 0.0f);
    return since < PUSH_OFF ? since * since / (2.0f * PUSH_OFF) : seconds;
}

/// The like of `arc`, `seconds` after the start of an arc that takes `lasts` seconds and sets in and ends smoothly.
float smoothArc(float seconds, float lasts) {
    return 4.0f * setsIn(seconds) * setsIn(lasts - seconds) / (lasts * lasts);
}

/// How much of its speed a character has on a way whose angle to where it looks has the cosine `ahead`.
float shareOfSpeed(float ahead) {
    return ahead >= 0.0f ? std::lerp(SIDEWAYS, 1.0f, ahead) : std::lerp(SIDEWAYS, BACKWARDS, -ahead);
}

/// Halfway eased from 0 to 1.
float eased(float share) {
    const float inside = std::clamp(share, 0.0f, 1.0f);
    return inside * inside * (3.0f - 2.0f * inside);
}

}  // namespace

std::unique_ptr<Roamer> Roamer::create(
    std::shared_ptr<const RoamingMotion> motion,
    Junk::Physics::PhysicsWorld& world,
    const RoamerBody& body,
    const Standing& start) {
    if (motion == nullptr || !(body.m_legLength > 0.0f) || !(body.m_height > 2.0f * BODY_RADIUS)) {
        JUNK_LOG_ERROR(TAG, "createRoamerFailed: reason=", motion == nullptr ? "noMotion" : "measures");
        return nullptr;
    }
    std::unique_ptr<Roamer> roamer(new Roamer(std::move(motion), world, body, start));
    if (roamer->m_glider == nullptr) {
        JUNK_LOG_ERROR(TAG, "createRoamerFailed: reason=world");
        return nullptr;
    }
    return roamer;
}

Roamer::Roamer(
    std::shared_ptr<const RoamingMotion> motion,
    Junk::Physics::PhysicsWorld& world,
    const RoamerBody& body,
    const Standing& start) :
        m_motion(std::move(motion)),
        m_body(body),
        m_floor(world),
        m_obstacles(world),
        m_clearance(std::make_unique<Clearance>(world, BODY_RADIUS - CLOSE_BY, body.m_height, STEP)),
        m_glider(GlidingBody::create(
            world,
            {.m_feet = start.m_place,
             .m_radius = BODY_RADIUS,
             .m_height = body.m_height,
             .m_clears = STEP,
             .m_layer = body.m_layer})),
        m_matcher(m_motion->database(), {.m_frame = m_motion->standingFrame()}) {
    if (m_glider != nullptr) {
        m_layers = 0;
        for (std::uint8_t layer = 0; layer < Junk::Physics::LAYER_COUNT; ++layer) {
            m_layers |= world.layersCollide(body.m_layer, layer) ? Junk::Physics::LayerMask{1} << layer : 0U;
        }
        m_floor.setFilter(filter());
        m_obstacles.setFilter({.m_layers = m_body.m_climbs & m_layers, .m_ignore = filter().m_ignore});
        m_clearance->setFilter(filter());
        moveTo(start);
    }
}

Roamer::~Roamer() = default;

void Roamer::moveTo(const Standing& standing) {
    m_standing = standing;
    m_velocity = {};
    m_steering = {
        .m_heading = standing.m_heading,
        .m_wantedHeading = standing.m_heading,
        .m_speedHalfLife = SPEED_HALF_LIFE,
        .m_headingHalfLife = HEADING_HALF_LIFE};
    m_glider->put(standing.m_place);
    m_doing = Doing::GOING;
    m_action = nullptr;
    m_matcher.stopPerforming();
    m_matcher.setPace(1.0f);
    m_floor.setReach(STEP);
    m_footing = 1.0f;
    m_loss = {};
    m_slope = {.m_height = standing.m_place.y};
}

const Standing& Roamer::standing() const noexcept {
    return m_standing;
}

Creator::CharacterPlace Roamer::place() const noexcept {
    return {.m_position = m_standing.m_place, .m_heading = m_standing.m_heading, .m_onTheSpot = false};
}

float Roamer::wantedHeading() const noexcept {
    return m_steering.m_wantedHeading;
}

const Vec3& Roamer::velocity() const noexcept {
    return m_velocity;
}

Doing Roamer::doing() const noexcept {
    return m_doing;
}

const Action* Roamer::action() const noexcept {
    return m_action;
}

const PhysicsFloor& Roamer::floor() const noexcept {
    return m_floor;
}

Junk::Physics::QueryFilter Roamer::filter() const noexcept {
    return {.m_layers = m_layers, .m_ignore = m_glider->body()};
}

const Junk::Animation::MotionMatcher& Roamer::matcher() const noexcept {
    return m_matcher;
}

void Roamer::advance(float seconds, const RoamWish& wish) {
    if (!(seconds > 0.0f)) {
        return;
    }
    seconds = std::min(seconds, LONGEST_STEP);
    const Vec3 before = m_standing.m_place;
    m_jumpWaits = wish.m_jumps && !m_jumpIsHeld ? JUMP_WAITS : m_jumpWaits - seconds;
    m_jumpIsHeld = wish.m_jumps;
    RoamWish now = wish;
    const bool isCarriedOn = m_doing == Doing::FALLING || (m_doing == Doing::GOING && m_matcher.isPerforming());
    if (isCarriedOn && m_approach.has_value()) {
        m_jumpWaits = std::max(m_jumpWaits, 2.0f * seconds);
    } else if (m_doing == Doing::GOING && m_jumpWaits > 0.0f && !isCarriedOn) {
        const bool wantsAhead = length(wish.m_way) > STANDS;
        const std::optional<Approach> approached = std::exchange(m_approach, std::nullopt);
        const Vec3 way = wantsAhead               ? normalize(wish.m_way)
                         : approached.has_value() ? approached->m_way
                                                  : wayOf(m_standing.m_heading);
        if (startAction(way, wantsAhead)) {
            m_jumpWaits = 0.0f;
        }
        if (m_approach.has_value()) {
            now = {.m_way = m_approach->m_way, .m_runs = wish.m_runs || m_approach->m_runs};
            m_jumpWaits = m_approachesFor > 0.0f ? std::max(m_jumpWaits, 2.0f * seconds) : 0.0f;
        }
    } else {
        m_approach.reset();
    }
    m_approachesFor = m_approach.has_value() ? m_approachesFor - seconds : LONGEST_APPROACH;
    m_doesFor += seconds;
    switch (m_doing) {
        case Doing::GOING:
            go(seconds, now);
            break;
        case Doing::ACTING:
            act(seconds);
            break;
        case Doing::FALLING:
            fall(seconds);
            break;
    }
    m_velocity = (m_standing.m_place - before) * (1.0f / seconds);
    const bool isInAir =
        m_doing == Doing::FALLING ||
        (m_doing == Doing::ACTING && (m_matcher.frame().m_frame >= m_action->m_leaves || isRise(*m_action)) &&
         m_matcher.frame().m_frame < m_action->m_stands);
    const float change = seconds / FOOTING_CHANGES;
    m_footing = std::clamp(m_footing + (isInAir ? -change : change), 0.0f, 1.0f);
}

Vec3 Roamer::wantedSpeed(const RoamWish& wish) const {
    const float asked = std::min(length(wish.m_way), 1.0f);
    if (asked <= STANDS) {
        return {};
    }
    const Bearing& bearing = m_body.m_bearing;
    float fastest = wish.m_crouches ? CROUCHES * bearing.m_walks
                    : wish.m_runs   ? RUNS * bearing.m_runs
                                    : WALKS * bearing.m_walks;
    if (wish.m_facing.has_value()) {
        fastest *= shareOfSpeed(std::cos(headingOf(wish.m_way) - *wish.m_facing));
    }
    fastest /= 1.0f + std::max(UPHILL * m_slope.m_grade, -DOWNHILL * m_slope.m_grade);
    return normalize(Vec3{wish.m_way.x, 0.0f, wish.m_way.z}) * (fastest * asked * m_body.m_legLength);
}

void Roamer::go(float seconds, const RoamWish& wish) {
    const float leg = m_body.m_legLength;
    const Vec3 wanted = wantedSpeed(wish);
    m_steering.m_wantedSpeed = wanted;
    if (m_matcher.isPerforming() && m_doesFor > CATCHES_FOR && length(wanted) > 0.0f) {
        m_matcher.stopPerforming();
    }
    if (wish.m_facing.has_value()) {
        m_steering.m_wantedHeading = *wish.m_facing;
    } else if (length(wanted) > 0.0f) {
        m_steering.m_wantedHeading = headingOf(wanted);
    }

    Steering seen = m_steering;
    const float loses = length(m_loss);
    if (loses > 0.0f) {
        const Vec3 against = m_loss * (1.0f / loses);
        const float stops = eased((loses - 0.5f * PUSHES) / (0.5f * PUSHES));
        seen.m_wantedSpeed = wanted - against * (std::max(dot(wanted, against), 0.0f) * stops);
        seen.m_speed = m_steering.m_speed - against * (std::max(dot(m_steering.m_speed, against), 0.0f) * stops);
    }
    std::vector<PathPoint> path = forecast(seen, m_matcher.database().ahead());
    for (PathPoint& point : path) {
        point.m_place = {point.m_place.x / leg, point.m_place.y / leg};
    }
    m_matcher.setGoal(path, static_cast<std::uint32_t>(wish.m_crouches ? MotionTag::CROUCH : MotionTag::GO));
    const Standing step = m_matcher.advance(seconds);
    m_steering = steered(m_steering, seconds);
    m_standing.m_heading = m_steering.m_heading;

    const Vec3 from = m_glider->feet();
    Vec3 to = m_glider->glide(m_steering.m_speed, seconds);
    const Vec3 moved = to - from;
    if (length(moved) > length(m_steering.m_speed) * seconds + PUSHED_FROM) {
        m_off.m_amount = m_off.m_amount - (moved - m_steering.m_speed * seconds);
    }
    noteLoss(m_steering.m_speed - moved * (1.0f / seconds), seconds);
    fitSteps(step.m_place * (leg / seconds), turned(m_steering.m_speed - m_loss, -m_standing.m_heading), seconds);

    const float floor = floorUnder(to);
    if (to.y - floor > FALLS_FROM) {
        m_standing.m_place = to + m_off.m_amount;
        startFalling();
        return;
    }
    to.y = floor;
    m_glider->put(to);
    const Slope slope = slopeAlong(to);
    const float left = std::exp2(-seconds / GRADE_HALF_LIFE);
    const float grade = std::lerp(slope.m_grade, m_slope.m_grade, left);
    const float jumps = slope.m_height - m_slope.m_height - grade * length(moved);
    m_off.m_amount.y = std::clamp(m_off.m_amount.y - jumps, -STEP, LOWEST_LAG);
    m_slope = {.m_height = slope.m_height, .m_grade = grade};
    m_floor.setReach(STEP + std::max(grade, 0.0f) * STEPS_AHEAD);
    m_off.settle(OFF_HALF_LIFE, seconds);
    m_standing.m_place = Vec3{to.x, slope.m_height, to.z} + m_off.m_amount;
}

void Roamer::noteLoss(const Vec3& lost, float seconds) {
    const Vec3 level{lost.x, 0.0f, lost.z};
    m_loss = level + (m_loss - level) * std::exp2(-seconds / NOTICES);
    m_steering.m_speed = m_steering.m_speed - (m_loss - limited(m_loss, PUSHES));
}

float Roamer::floorUnder(const Vec3& place) const {
    return m_floor.find(place, m_floor.reach())
        .value_or(Creator::FloorSpot{.m_height = place.y - NO_FLOOR_FOR})
        .m_height;
}

Roamer::Slope Roamer::slopeAlong(const Vec3& place) const {
    const Vec3 way = speedOf(m_steering.m_speed) > STANDS * m_body.m_legLength ? normalize(m_steering.m_speed)
                                                                               : wayOf(m_standing.m_heading);
    Slope slope{.m_height = place.y};
    float squares = 0.0f;
    for (int index = 1; index <= FLOOR_PLACES; ++index) {
        const float away = FLOOR_REACH * static_cast<float>(index) / static_cast<float>(FLOOR_PLACES);
        for (const float side : {-away, away}) {
            const float height = m_floor.under(place + way * side).m_height;
            const float over = std::abs(height - place.y) > STEP ? 0.0f : height - place.y;
            slope.m_height += over / static_cast<float>(2 * FLOOR_PLACES + 1);
            slope.m_grade += over * side;
            squares += side * side;
        }
    }
    slope.m_grade /= squares;
    return slope;
}

void Roamer::fitSteps(const Vec3& recorded, const Vec3& wanted, float seconds) {
    const float leg = m_body.m_legLength;
    const float fast = speedOf(recorded);
    const float counts = eased((fast / leg - STRIDES_FROM) / STRIDES_FROM);
    Vec3 aside{};
    Vec3 ahead{};
    float pace = 1.0f;
    if (counts > 0.0f) {
        const Vec3 way = recorded * (1.0f / fast);
        const Vec3 lacks = limited(wanted - recorded, MOST_FIT * fast) * (counts / fast);
        aside = lacks * way.x;
        ahead = lacks * way.z;
        const float atOnce = fast / m_pace;
        pace = std::lerp(1.0f, std::clamp(dot(wanted, way) / atOnce, SLOWEST_PACE, FASTEST_PACE), counts);
    }
    const float left = std::exp2(-seconds / FIT_HALF_LIFE);
    m_stepsAside = aside + (m_stepsAside - aside) * left;
    m_stepsAhead = ahead + (m_stepsAhead - ahead) * left;
    m_pace = pace + (m_pace - pace) * left;
    m_matcher.setPace(m_pace);
}

bool Roamer::startAction(const Vec3& way, bool wantsAhead) {
    const float leg = m_body.m_legLength;
    const float speed = std::max(dot(m_velocity, way), 0.0f);
    const bool isFast = speed > LEAPS_FROM * leg;
    const std::optional<ObstacleAhead> obstacle = findObstacle(
        m_obstacles,
        m_glider->feet(),
        way,
        {.m_step = STEP,
         .m_farthest = CLOSE_AHEAD + (wantsAhead ? std::max(speed, WALKS * leg) : 0.0f),
         .m_width = 2.0f * BODY_RADIUS});
    if (obstacle.has_value()) {
        const std::optional<Plan> plan = planOver(*obstacle, way, isFast, wantsAhead);
        const bool isLast = obstacle->m_distance < LAST_MOMENT * speed + LAST_REACH * leg;
        if (plan.has_value() && plan->m_action->m_kind == ActionKind::CLIMB &&
            plan->m_runUp > CLIMBS_WITHIN + CLIMBS_SOONER * speed) {
            m_approach = Approach{.m_way = way};
            return false;
        }
        if (plan.has_value() && (isLast || plan->m_cost < FITS || plan->m_action->m_kind == ActionKind::CLIMB)) {
            begin(*plan, way);
            return true;
        }
        if (obstacle->m_highest < HIGHEST_CLIMB * leg && !(isLast && !isFast && !plan.has_value())) {
            m_approach = Approach{.m_way = way, .m_runs = obstacle->m_distance > RUNS_UP_FROM};
            return false;
        }
    }

    const Vec3 onwards = isFast ? normalize(Vec3{m_velocity.x, 0.0f, m_velocity.z}) : wayOf(m_standing.m_heading);
    std::optional<Plan> best;
    if (!obstacle.has_value() && isFast) {
        considerAll({ActionKind::LEAP}, {}, onwards, true, best);
    } else if (!obstacle.has_value() && wantsAhead) {
        considerAll({ActionKind::HOP_AHEAD}, {}, onwards, true, best);
    }
    if (!isFast && !best.has_value()) {
        considerAll({ActionKind::HOP}, {}, onwards, true, best);
    }
    if (best.has_value()) {
        begin(*best, onwards);
    }
    return best.has_value();
}

std::optional<Roamer::Plan>
Roamer::planOver(const ObstacleAhead& obstacle, const Vec3& way, bool isFast, bool wantsAhead) const {
    const float leg = m_body.m_legLength;
    const float height = obstacle.m_highest / leg;
    const bool isOver = obstacle.m_depth < DEEPEST_LEAP && obstacle.m_behind < obstacle.m_height;
    Plan wanted{
        .m_runUp = obstacle.m_distance,
        .m_flight = isOver ? obstacle.m_depth : -1.0f,
        .m_landing = isOver ? obstacle.m_behind : obstacle.m_height,
        .m_rise = obstacle.m_highest + CLEARS,
        .m_front = obstacle.m_distance,
        .m_height = obstacle.m_height,
        .m_depth = obstacle.m_depth};
    std::optional<Plan> best;
    if (height < (isFast ? HIGHEST_LEAP : HIGHEST_HOP)) {
        const ActionKind leap = wantsAhead ? ActionKind::LEAP : ActionKind::LEAP_AND_STOP;
        considerAll({leap, ActionKind::HOP_AHEAD}, wanted, way, false, best);
    }
    if (isOver && height > LOWEST_VAULT && height < HIGHEST_VAULT && obstacle.m_depth < DEEPEST_VAULT) {
        considerAll({ActionKind::VAULT}, wanted, way, false, best);
    }
    const float speed = std::max(dot(m_velocity, way), 0.0f);
    const bool isNear = !isFast || obstacle.m_distance < CLIMBS_FROM * speed + 0.5f * leg;
    if (isNear && height > LOWEST_CLIMB && height < HIGHEST_CLIMB && obstacle.m_depth > SHORTEST_TOP) {
        wanted.m_landing = obstacle.m_height;
        considerAll({ActionKind::CLIMB}, wanted, way, false, best);
    }
    return best;
}

void Roamer::considerAll(
    std::initializer_list<ActionKind> kinds,
    const Plan& wanted,
    const Vec3& way,
    bool isFree,
    std::optional<Plan>& best) const {
    for (const Action& action : m_motion->actions()) {
        if (std::ranges::find(kinds, action.m_kind) != kinds.end()) {
            consider(action, wanted, way, isFree, best);
        }
    }
}

bool Roamer::hasRoom(const Plan& plan, const Vec3& way, float runUp, bool isFree) const {
    const Vec3 feet = m_glider->feet();
    Vec3 landing = feet + way * (runUp + plan.m_flight);
    if (!isFree) {
        landing.y += plan.m_landing;
        return m_clearance->isAt(landing);
    }
    landing.y = m_floor.find(landing, MOST_RISE).value_or(Creator::FloorSpot{.m_height = feet.y}).m_height;
    const Vec3 over{landing.x, std::max(landing.y, feet.y), landing.z};
    return m_clearance->isAt(landing) && m_clearance->isBetween(feet, over);
}

void Roamer::consider(const Action& action, const Plan& wanted, const Vec3& way, bool isFree, std::optional<Plan>& best)
    const {
    const MotionDatabase& database = m_matcher.database();
    const float leg = m_body.m_legLength;
    const float recorded = action.flight() * leg;
    const float speed = std::max(dot(m_velocity, way), 0.0f);
    const float lasts = static_cast<float>(action.m_lands - action.m_leaves) / database.rate();
    const float carried = action.m_kind == ActionKind::HOP_AHEAD ? std::max(speed * lasts, recorded) : speed * lasts;
    const float natural = std::clamp(carried, recorded / LONGEST_STRETCH, recorded * LONGEST_STRETCH);
    const bool isMadeForObstacles = action.m_front > 0.0f;
    const float soles = action.m_soles * leg + (isMadeForObstacles ? CLEARS : 0.0f);
    Plan plan = wanted;
    plan.m_action = &action;
    plan.m_flight = isMadeForObstacles ? recorded : natural;
    plan.m_rise = 0.0f;
    float runUp = 0.0f;
    if (isMadeForObstacles) {
        runUp = wanted.m_front - action.m_front * leg;
        if (runUp < -STEPS_BACK) {
            return;
        }
    } else if (!isFree) {
        const bool isOver = wanted.m_flight >= 0.0f;
        const float least = isOver ? wanted.m_flight + 2.0f * KEEPS_OFF : ONTO + KEEPS_OFF;
        plan.m_flight = std::max(natural, least);
        runUp =
            isOver ? wanted.m_runUp - 0.5f * (plan.m_flight - wanted.m_flight) : wanted.m_runUp + ONTO - plan.m_flight;
        if (runUp < 0.0f) {
            plan.m_flight = std::max(plan.m_flight + runUp, least);
            runUp = std::max(wanted.m_runUp - KEEPS_OFF, 0.0f);
        }
    }
    if (action.m_kind == ActionKind::VAULT) {
        plan.m_flight = std::max(recorded, action.m_front * leg + wanted.m_depth + KEEPS_OFF);
    }
    if (plan.m_flight > LONGEST_STRETCH * recorded) {
        return;
    }
    if (!isFree && action.m_kind != ActionKind::CLIMB) {
        const auto riseAt = [&](float distance) {
            const float share = std::clamp(distance / plan.m_flight, 0.25f, 0.75f);
            return (wanted.m_rise - eased(share) * wanted.m_landing) / arc(share) - soles;
        };
        const float front = wanted.m_front - runUp;
        plan.m_rise = riseAt(front);
        if (wanted.m_flight >= 0.0f) {
            plan.m_rise = std::max(plan.m_rise, riseAt(front + wanted.m_flight));
        }
        plan.m_rise = std::max(plan.m_rise, isMadeForObstacles ? -MOST_DROP : 0.0f);
        if (plan.m_rise > MOST_RISE) {
            return;
        }
    }
    const float recordedRunUp = length(action.at(action.m_leaves).m_place - action.at(action.m_first).m_place) * leg;
    if (!hasRoom(plan, way, isFree ? recordedRunUp : runUp, isFree)) {
        return;
    }
    const float stretch = std::log(plan.m_flight / std::max(recorded, 0.1f));
    const float shape = (isFree ? 0.0f : LENGTH_COST * std::abs(stretch)) + RISE_COST * std::abs(plan.m_rise);
    const float flight = plan.m_flight;
    for (std::uint32_t frame = action.m_first; frame <= action.m_leaves; ++frame) {
        const float gone = length(action.at(action.m_leaves).m_place - action.at(frame).m_place) * leg;
        const float left = static_cast<float>(action.m_leaves - frame + 1) / database.rate();
        const float goes = isFree ? std::max(speed * left, gone) : std::max(runUp, -BACKS_UP * left);
        const float hurries = isFree ? 0.0f : std::abs(goes - gone) / (left * leg);
        const float closer = isFree ? 0.0f : goes - runUp;
        const float strays = isFree ? 0.0f : std::abs(goes - speed * left);
        const float waits = isFree ? std::max(left - SOON, 0.0f) : 0.0f;
        const float fits = shape + PACE_COST * hurries + CLOSER_COST * closer + STRAY_COST * strays + WAIT_COST * waits;
        for (const bool isMirrored : {false, true}) {
            const MotionFrame start{.m_frame = frame, .m_isMirrored = isMirrored};
            const float cost = fits + database.difference(m_matcher.frame(), start);
            if (!best.has_value() || cost < best->m_cost) {
                plan.m_start = start;
                plan.m_runUp = goes;
                plan.m_flight = flight - closer;
                plan.m_cost = cost;
                best = plan;
            }
        }
    }
}

void Roamer::begin(const Plan& plan, const Vec3& way) {
    const Action& action = *plan.m_action;
    const float leg = m_body.m_legLength;
    const Vec3 from = m_standing.m_place;
    Vec3 landing = from + way * (plan.m_runUp + plan.m_flight);
    landing.y = m_glider->feet().y + plan.m_landing;
    if (action.m_kind != ActionKind::CLIMB) {
        landing.y = m_floor.find(landing, STEP).value_or(Creator::FloorSpot{.m_height = landing.y}).m_height;
    }
    const float heading = headingOf(way);
    const Standing leaves{.m_place = from + way * plan.m_runUp, .m_heading = heading};
    const Standing lands{.m_place = landing, .m_heading = heading};
    const Standing after{
        .m_place = {0.0f, 0.0f, length(action.at(action.m_last).m_place - action.at(action.m_lands).m_place) * leg}};

    std::vector<PathAnchor> anchors{{plan.m_start.m_frame, m_standing}};
    if (action.m_leaves > plan.m_start.m_frame) {
        anchors.push_back({action.m_leaves, leaves});
    }
    anchors.push_back({action.m_lands, lands});
    anchors.push_back({action.m_last, standingAt(lands, after)});
    m_warp = PathWarp::create(m_matcher.database(), plan.m_start, anchors);
    if (!m_warp.has_value()) {
        return;
    }
    m_action = plan.m_action;
    m_rise = plan.m_rise;
    m_doesFor = 0.0f;
    m_doing = Doing::ACTING;
    m_matcher.perform(plan.m_start, endOf(action));
    const float rate = m_matcher.database().rate();
    const Vec3 next = (m_warp->at(plan.m_start.m_frame + 1).m_place - from) * rate;
    m_off = {.m_speed = Vec3{m_velocity.x - next.x, 0.0f, m_velocity.z - next.z}};
    m_floor.setReach(std::max(plan.m_landing + STEP, JUMP_REACH));
    takeHold(plan, way);
}

void Roamer::takeHold(const Plan& plan, const Vec3& way) {
    const float leg = m_body.m_legLength;
    const Quat heading = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, headingOf(way));
    const bool isMirrored = plan.m_start.m_isMirrored;
    const Vec3 front = m_glider->feet() + way * plan.m_front;
    for (std::size_t side = 0; side < m_grasps.size(); ++side) {
        const ActionHold& hold = plan.m_action->m_holds[isMirrored ? 1 - side : side];
        m_grasps[side] = {.m_first = hold.m_first, .m_last = hold.m_last};
        if (hold.m_last == 0) {
            continue;
        }
        const float beyond = std::min(hold.m_beyond * leg, 0.5f * plan.m_depth);
        const float across = (isMirrored ? -1.0f : 1.0f) * hold.m_across * leg;
        Vec3 palm = front + rotate(heading, Vec3{across, 0.0f, beyond});
        palm.y += plan.m_height;
        palm.y = m_floor.find(palm, STEP).value_or(Creator::FloorSpot{.m_height = palm.y}).m_height;
        Vec3 wrist = hold.m_wrist.translation * leg;
        Quat turn = hold.m_wrist.rotation;
        if (isMirrored) {
            wrist.x = -wrist.x;
            turn = {turn.x, -turn.y, -turn.z, turn.w};
        }
        m_grasps[side].m_wrist = {.translation = palm + rotate(heading, wrist), .rotation = normalize(heading * turn)};
    }
}

float Roamer::moment() const noexcept {
    return static_cast<float>(m_matcher.frame().m_frame) + m_matcher.share();
}

std::array<Creator::SteeredHand, 2> Roamer::hands() const {
    std::array<Creator::SteeredHand, 2> hands{};
    const float rate = m_matcher.database().rate();
    for (std::size_t side = 0; side < hands.size() && m_doing == Doing::ACTING; ++side) {
        const Grasp& grasp = m_grasps[side];
        const float since = (moment() - static_cast<float>(grasp.m_first)) / rate;
        const float over = (moment() - static_cast<float>(grasp.m_last)) / rate;
        if (grasp.m_last > 0) {
            hands[side] = {
                .m_share = eased(std::min(1.0f + since / GRASPS_IN, m_doesFor / GRASPS_IN)) *
                           (1.0f - eased(over / LETS_GO_IN)),
                .m_wrist = grasp.m_wrist};
        }
    }
    return hands;
}

bool Roamer::rise(const Lying& lying) {
    const MotionDatabase& database = m_matcher.database();
    const Vec3 up = rotate(conjugate(lying.m_hips.rotation), Y_AXIS);
    const Action* best = nullptr;
    MotionFrame start;
    std::vector<Transform> pose;
    float least = 0.0f;
    for (const Action& action : m_motion->actions()) {
        if (!isRise(action)) {
            continue;
        }
        for (const bool isMirrored : {false, true}) {
            const MotionFrame first{.m_frame = action.m_first, .m_isMirrored = isMirrored};
            std::vector<Transform> begins(database.nodeCount());
            database.sample(first, 0.0f, begins);
            float cost = LIES_ALIKE * Junk::Core::length(up - rotate(conjugate(begins[0].rotation), Y_AXIS));
            const std::size_t joints = std::min(lying.m_joints.size(), begins.size());
            for (std::size_t joint = 1; joint < joints; ++joint) {
                cost += 1.0f - std::abs(dot(lying.m_joints[joint], begins[joint].rotation));
            }
            if (best == nullptr || cost < least) {
                best = &action;
                start = first;
                least = cost;
                pose = std::move(begins);
            }
        }
    }
    if (best == nullptr) {
        return false;
    }

    const float leg = m_body.m_legLength;
    const auto headOf = [](const Quat& hips) { return headingOf(rotate(hips, Y_AXIS)); };
    Standing from{.m_heading = headOf(lying.m_hips.rotation) - headOf(pose[0].rotation)};
    const Vec3 hips = pose[0].translation * leg;
    from.m_place =
        lying.m_hips.translation - rotate(Quat::fromAxisAngle(Y_AXIS, from.m_heading), Vec3{hips.x, 0.0f, hips.z});
    from.m_place.y = m_floor.under(lying.m_hips.translation).m_height;
    Standing way = best->at(best->m_last);
    const float side = start.m_isMirrored ? -1.0f : 1.0f;
    way.m_place = {side * way.m_place.x * leg, 0.0f, way.m_place.z * leg};
    way.m_heading *= side;
    Standing to = standingAt(from, way);
    to.m_place.y = m_floor.under(to.m_place).m_height;
    if (std::abs(to.m_place.y - from.m_place.y) > STEP || !m_clearance->isAt(to.m_place)) {
        to = from;
    }

    moveTo(from);
    m_warp = PathWarp::create(database, start, std::array<PathAnchor, 2>{{{start.m_frame, from}, {best->m_last, to}}});
    if (!m_warp.has_value()) {
        return false;
    }
    m_action = best;
    m_rise = 0.0f;
    m_doesFor = 0.0f;
    m_doing = Doing::ACTING;
    m_matcher.perform(start, endOf(*best));
    m_off = {};
    m_grasps = {};
    m_footing = 0.0f;
    return true;
}

void Roamer::act(float seconds) {
    const float rate = m_matcher.database().rate();
    const float lasts = static_cast<float>(m_action->m_lands - m_action->m_leaves) / rate;
    const auto flown = [&] { return (moment() - static_cast<float>(m_action->m_leaves)) / rate; };
    const float soles = m_action->m_soles * m_body.m_legLength;
    const bool flies = flown() > 0.0f && flown() < lasts;
    m_matcher.setPace(flies ? std::sqrt(soles / (soles + m_rise)) : isRise(*m_action) ? RISES_AT : 1.0f);
    const float turning = -m_standing.m_heading;
    std::ignore = m_matcher.advance(seconds);
    const std::uint32_t frame = m_matcher.frame().m_frame;
    m_off.settle(OFF_HALF_LIFE, seconds);
    m_standing = m_warp->at(frame, m_matcher.share());
    const float raised = lasts > 0.0f ? m_rise * smoothArc(flown(), lasts) : 0.0f;
    m_standing.m_place = m_standing.m_place + m_off.m_amount + Vec3{0.0f, raised, 0.0f};

    const Vec3 moved = m_standing.m_place - m_glider->feet();
    m_glider->put(m_standing.m_place);
    const Vec3 velocity{moved.x / seconds, 0.0f, moved.z / seconds};
    m_steering = {
        .m_speed = velocity,
        .m_heading = m_standing.m_heading,
        .m_turning = (turning + m_standing.m_heading) / seconds,
        .m_wantedHeading = m_standing.m_heading,
        .m_speedHalfLife = SPEED_HALF_LIFE,
        .m_headingHalfLife = HEADING_HALF_LIFE};
    m_slope = {.m_height = m_standing.m_place.y};
    const bool isSteeredFromLanding = !isRise(*m_action) && m_action->m_kind != ActionKind::CLIMB;
    if (frame >= (isSteeredFromLanding ? m_action->m_lands : endOf(*m_action))) {
        m_matcher.setPace(1.0f);
        m_floor.setReach(STEP);
        m_action = nullptr;
        m_off = {.m_speed = {0.0f, isSteeredFromLanding ? moved.y / seconds : 0.0f, 0.0f}};
        m_warp.reset();
        m_doesFor = 0.0f;
        m_doing = Doing::GOING;
    }
}

void Roamer::startFalling() {
    const Vec3 at = m_glider->feet();
    const float drop = at.y - floorUnder(at);
    const float lasts = std::sqrt(2.0f * drop / GRAVITY);
    m_sinks = 0.0f;
    const ActionKind kind =
        speedOf(m_velocity) > LEAPS_FROM * m_body.m_legLength ? ActionKind::LEAP : ActionKind::HOP_AHEAD;
    const MotionDatabase& database = m_matcher.database();
    MotionFrame best;
    float least = 0.0f;
    m_action = nullptr;
    for (const Action& action : m_motion->actions()) {
        const std::uint32_t apex = (action.m_leaves + action.m_lands) / 2;
        for (const bool isMirrored : {false, true}) {
            const MotionFrame start{.m_frame = apex, .m_isMirrored = isMirrored};
            const float cost = action.m_kind == kind ? database.difference(m_matcher.frame(), start) : 0.0f;
            if (action.m_kind == kind && (m_action == nullptr || cost < least)) {
                m_action = &action;
                best = start;
                least = cost;
            }
        }
    }
    if (m_action == nullptr) {
        return;
    }
    m_doing = Doing::FALLING;
    m_matcher.perform(best, m_action->m_last);
    const float left = static_cast<float>(m_action->m_lands - best.m_frame) / database.rate();
    m_matcher.setPace(std::clamp(left / std::max(lasts, 0.05f), 0.0f, 2.0f));
}

void Roamer::fall(float seconds) {
    std::ignore = m_matcher.advance(seconds);
    Vec3 to = m_glider->glide(m_steering.m_speed, seconds);
    m_sinks += GRAVITY * seconds;
    const float floor = floorUnder(to);
    to.y = std::max(to.y - m_sinks * seconds, floor);
    m_glider->put(to);
    m_off.settle(OFF_HALF_LIFE, seconds);
    m_standing.m_place = to + m_off.m_amount;
    if (m_matcher.frame().m_frame + 1 >= m_action->m_lands) {
        m_matcher.setPace(0.0f);
    }
    if (to.y > floor) {
        return;
    }
    m_matcher.setPace(1.0f);
    m_slope = {.m_height = to.y};
    m_matcher.perform(
        {.m_frame = m_action->m_lands, .m_isMirrored = m_matcher.frame().m_isMirrored},
        std::min(m_action->m_lands + 2 * LANDS_FOR, m_action->m_last));
    m_action = nullptr;
    m_doesFor = 0.0f;
    m_doing = Doing::GOING;
}

void Roamer::sample(std::span<Transform> pose) const {
    m_matcher.sample(pose);
    if (m_doing == Doing::GOING) {
        for (const std::uint32_t ankle : m_motion->ankles()) {
            Vec3& place = pose[ankle].translation;
            place = place + m_stepsAside * place.x + m_stepsAhead * place.z;
        }
    }
    m_motion->holdFingers(speedOf(m_velocity) / m_body.m_legLength, pose);
    m_motion->carriage().apply(m_body.m_bearing, pose);
}

std::uint32_t Roamer::numberOf(const MotionFrame& frame) const noexcept {
    return frame.m_frame / 2 * 2 + (frame.m_isMirrored ? 1 : 0);
}

std::uint32_t Roamer::momentIn(float seconds) const {
    const MotionDatabase& database = m_matcher.database();
    const MotionStretch& stretch = database.stretchOf(m_matcher.frame().m_frame);
    MotionFrame then = m_matcher.frame();
    then.m_frame = std::min(
        then.m_frame + static_cast<std::uint32_t>(seconds * database.rate() + m_matcher.share()),
        stretch.m_first + stretch.m_frames - 1);
    return numberOf(then);
}

void Roamer::sampleMoment(std::uint32_t moment, std::span<Transform> pose) const {
    m_matcher.database().sample({.m_frame = moment / 2 * 2, .m_isMirrored = moment % 2 != 0}, 0.0f, pose);
    m_motion->holdFingers(0.0f, pose);
    m_motion->carriage().apply(m_body.m_bearing, pose);
}

float Roamer::footing() const {
    return m_footing;
}

}  // namespace MakersDozen::Roaming
