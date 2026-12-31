#include "MakersDozen/Riding/Rider.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "Turning.h"

namespace MakersDozen::Riding {

namespace {

using Junk::Animation::Standing;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Vehicles::BodyStyle;
using Vehicles::Part;
using Vehicles::Posture;
using Vehicles::WayIn;

constexpr float HALF_TURN = std::numbers::pi_v<float>;

/// How long the body takes from the motion before to getting in, and from getting out to that after, in seconds.
constexpr float TAKES_OVER = 0.34f;
/// How much faster people get out than in.
constexpr float LEAVES_FASTER = 1.12f;

/// How far a steering wheel takes a hand along, in radians, before the hand slides on it.
constexpr float HANDS_FOLLOW = 1.25f;
/// Up to which share of its length an arm holds a control without the back bending for it.
constexpr float ARM_COMFORTABLE = 0.90f;
constexpr int BEND_STEPS = 4;
/// How far the back leans to reach something, in radians, and how much of its length a hand gets nearer by that before
/// it slides.
constexpr float LEANS_AHEAD = 1.0f;
constexpr float LEANS_BACK = 0.35f;
constexpr float LEANS_ASIDE = 0.55f;
/// The same of someone who sits on the floor with outstretched legs.
constexpr float LEANS_ON_FLOOR = 0.50f;
/// How far someone moves along a bench for each radian of that, in metres, and how far the back turns to bring the
/// shoulder nearer whose arm reaches.
constexpr float SLIDES_ALONG_BENCH = 0.16f;
constexpr float TURNS_TO_REACH = 0.35f;
constexpr float LEANS_BEFORE_SLIDING = 0.20f;
/// How much of a lean of the pelvis the back above it makes up for.
constexpr float STAYS_UPRIGHT = 0.45f;
/// How far a hand turns around a bar to go along with its forearm, in radians, and in how many steps that is found.
constexpr float ROLLS_FURTHEST = 1.4f;
constexpr float ROLL_SHARE = 0.8f;
/// How far a bar can lie aslant across the palm, in radians.
constexpr float SLANTS_FURTHEST = 0.40f;
constexpr int ROLL_STEPS = 4;
/// How soon a foot that is lifted hangs from its shin.
constexpr float HANGS_SOON = 1.8f;
/// How long a hand takes to close, and to open, in seconds.
constexpr float CLOSES = 0.12f;

/// How the body sways for each metre a second squared: forwards, to the side, and up; and how far at most.
constexpr Vec3 SWAYS{0.013f, 0.016f, 0.0016f};
constexpr float SWAYS_FURTHEST = 0.16f;
constexpr float BOUNCES_FURTHEST = 0.022f;
constexpr float SWAY_HALF_LIFE = 0.11f;
constexpr float PUSH_HALF_LIFE = 0.05f;
/// How much of the tilt of the vehicle the head goes along with.
constexpr float HEAD_TILTS = 0.35f;
/// How far the head turns to where the vehicle steers, for each radian of the wheels or bars.
constexpr float LOOKS_INTO_TURN = 0.45f;

/// Below which speed riders of cycles stand on one foot, in metres a second, and how long lifting it takes.
constexpr float STANDS_BELOW = 1.2f;
constexpr float LIFTS_FOOT = 0.36f;

/// How far a rower bends for each metre that the oars go away, and how far a paddler turns with the paddle.
constexpr float ROWS = 1.25f;
constexpr float ROWS_FURTHEST = 0.55f;
constexpr float TWISTS = 0.40f;
constexpr float PADDLES = 1.0f;
constexpr float TWISTS_FURTHEST = 0.5f;
constexpr float PADDLES_FURTHEST = 0.75f;

float halved(float halfLife, float seconds) {
    return std::exp2(-std::max(seconds, 0.0f) / halfLife);
}

/// Which share of `slides` brings a hand that is `way` from its shoulder within `reach` of it, or nearest to that.
float slideToReach(const Vec3& way, const Vec3& slides, float reach) {
    const float beyond = dot(way, way) - reach * reach;
    const float nearer = -dot(way, slides);
    if (beyond <= 0.0f || nearer <= 0.0f) {
        return 0.0f;
    }
    const float along = dot(slides, slides);
    const float over = std::max(nearer * nearer - along * beyond, 0.0f);
    return std::min((nearer - std::sqrt(over)) / along, 1.0f);
}

/// The turn about the vertical that faces the same way as `turn`.
Quat uprightOf(const Quat& turn) {
    return turnAbout(Y_AXIS, headingOf(turn));
}

/// How the pelvis and the back above it share a bend forwards.
std::pair<float, float> sharedBend(float bend) {
    return bend < 0.0f ? std::pair{bend, 0.0f} : std::pair{0.55f * bend, 0.45f * bend};
}

}  // namespace

Rider::Rider(const RiderFigure& figure, const Vehicles::VehicleRecipe& recipe) :
        Rider(figure, Vehicles::driverPlaceOf(recipe), Vehicles::rigOf(recipe)[Part::STEERING_WHEEL]) {
}

Rider::Rider(const RiderFigure& figure, const Vehicles::DriverPlace& place) :
        Rider(figure, place, Vehicles::RigPart{}) {
}

Rider::Rider(const RiderFigure& figure, const Vehicles::DriverPlace& place, const Vehicles::RigPart& wheel) :
        m_figure(figure), m_place(place), m_wheel(wheel) {
    for (std::size_t side = 0; side < m_fingers.size(); ++side) {
        const Vehicles::HandHold& hold = m_place.m_hands[side];
        m_fingers[side] = hold.m_isFlat ? figure.laidFlat(side) : figure.closedAround(side, hold.m_radius);
        m_onHandle[side] = figure.closedAround(side, 0.012f);
    }
}

Standing Rider::spot(float ground) const {
    return boardingSpotOf(m_place, m_figure.measures(), ground);
}

void Rider::begin(const Mount& mount, const BoardingSpot& spot) {
    m_plan = boardingPlanOf(m_place, m_figure.measures(), spot);
    m_beside = mount.m_body;
    m_velocity = mount.m_velocity;
    m_push = {};
    m_sway = {};
    m_footUp = 0.0f;
    m_turned = 0.0f;
}

void Rider::board(
    const Mount& mount,
    const Standing& standing,
    const std::array<Transform, 2>& balls,
    const SteeredMotionInterface& before) {
    const Transform toMount = undone(mount.m_body);
    begin(
        mount,
        {.m_standing =
             {.m_place = transformPoint(toMount, standing.m_place),
              .m_heading = std::remainder(standing.m_heading - headingOf(mount.m_body.rotation), 2.0f * HALF_TURN)},
         .m_balls = balls});
    m_other = &before;
    m_time = 0.0f;
    m_doing = m_plan.m_seconds > 0.0f ? Doing::BOARDING : Doing::SITTING;
    hold(mount, 0.0f);
}

void Rider::sit(const Mount& mount) {
    begin(mount, {.m_standing = spot(0.0f)});
    m_time = m_plan.m_seconds;
    m_doing = Doing::SITTING;
    m_other = nullptr;
    hold(mount, 0.0f);
}

void Rider::leave(const Mount& mount, const Standing& standing, const SteeredMotionInterface& after) {
    const Transform toMount = undone(mount.m_body);
    BoardingSpot spot{
        .m_standing = {
            .m_place = transformPoint(toMount, standing.m_place),
            .m_heading = std::remainder(standing.m_heading - headingOf(mount.m_body.rotation), 2.0f * HALF_TURN)}};
    const Quat facing = turnAbout(Y_AXIS, standing.m_heading);
    for (std::size_t side = 0; side < spot.m_balls.size(); ++side) {
        const Transform atRest = m_figure.standingBall(side);
        spot.m_balls[side] = {
            .translation = standing.m_place + rotate(facing, atRest.translation), .rotation = facing * atRest.rotation};
    }
    m_plan = boardingPlanOf(m_place, m_figure.measures(), spot);
    m_beside = mount.m_body;
    m_other = &after;
    m_time = m_plan.m_seconds;
    m_doing = Doing::LEAVING;
    if (m_plan.m_seconds <= 0.0f) {
        m_doing = Doing::GONE;
        m_character = {.m_position = standing.m_place, .m_heading = standing.m_heading};
    }
}

void Rider::advance(float seconds, const Mount& mount) {
    if (m_doing == Doing::BOARDING) {
        m_time = std::min(m_time + seconds, m_plan.m_seconds);
        m_doing = m_time >= m_plan.m_seconds ? Doing::SITTING : Doing::BOARDING;
    } else if (m_doing == Doing::LEAVING) {
        m_time = std::max(m_time - LEAVES_FASTER * seconds, 0.0f);
        m_doing = m_time <= 0.0f ? Doing::GONE : Doing::LEAVING;
    }
    giveWay(mount, seconds);
    hold(mount, seconds);
}

void Rider::giveWay(const Mount& mount, float seconds) {
    if (seconds <= 0.0f) {
        return;
    }
    const Vec3 change = (mount.m_velocity - std::exchange(m_velocity, mount.m_velocity)) * (1.0f / seconds);
    const Vec3 push = rotate(conjugate(mount.m_body.rotation), change);
    m_push = lerp(push, m_push, halved(PUSH_HALF_LIFE, seconds));
    const bool leansItself = isStoodBeside(m_place);
    const Vec3 sway{
        std::clamp(-SWAYS.x * m_push.z, -SWAYS_FURTHEST, SWAYS_FURTHEST),
        leansItself ? 0.0f : std::clamp(-SWAYS.y * m_push.x, -SWAYS_FURTHEST, SWAYS_FURTHEST),
        std::clamp(-SWAYS.z * m_push.y, -BOUNCES_FURTHEST, BOUNCES_FURTHEST)};
    m_sway.m_amount = m_sway.m_amount - sway;
    m_sway.settle(SWAY_HALF_LIFE, seconds);
    m_sway.m_amount = m_sway.m_amount + sway;
}

void Rider::steerWithin(Mount& mount) {
    Transform& wheel = mount[Part::STEERING_WHEEL];
    if (m_wheel.m_widest < HALF_TURN || wheel == Transform{}) {
        return;
    }
    const Quat& turn = wheel.rotation;
    const float angle = 2.0f * std::atan2(dot(Vec3{turn.x, turn.y, turn.z}, m_wheel.m_axis), turn.w);
    m_turned += std::remainder(angle - m_turned, 2.0f * HALF_TURN);
    m_turned = std::clamp(m_turned, -m_wheel.m_widest, m_wheel.m_widest);
    const float followed = HANDS_FOLLOW * std::tanh(m_turned / HANDS_FOLLOW);
    const Quat within = turnAbout(m_wheel.m_axis, followed);
    wheel = {.translation = m_wheel.m_pivot - rotate(within, m_wheel.m_pivot), .rotation = within};
}

Transform Rider::placeOf(const Touch& touch, const Mount& mount, const Vec3& shoulder, const Quat& upright) const {
    switch (touch.m_base) {
        case Touch::Base::WORLD:
            return touch.m_place;
        case Touch::Base::SHOULDER:
            return {
                .translation = shoulder + rotate(upright, touch.m_place.translation),
                .rotation = upright * touch.m_place.rotation};
        case Touch::Base::PART:
            break;
    }
    if (touch.m_part == Part::CRANKS) {
        const Transform& cranks = mount[Part::CRANKS];
        return {
            .translation = transformPoint(mount.m_body, transformPoint(cranks, touch.m_place.translation)),
            .rotation = mount.m_body.rotation * touch.m_place.rotation};
    }
    return compose(mount.m_body, compose(mount[touch.m_part], touch.m_place));
}

Rider::Reached Rider::reachedBy(
    std::span<const Touch> touches,
    const Mount& mount,
    const Transform& frame,
    const Vec3& shoulder,
    const Quat& upright) const {
    const auto next = std::ranges::upper_bound(touches, m_time, {}, &Touch::m_leaves);
    const std::size_t index =
        next == touches.begin() ? 0 : static_cast<std::size_t>(std::distance(touches.begin(), next)) - 1;
    const Touch& to = touches[index];
    const auto holdsOn = [](const Touch& touch) { return touch.m_base == Touch::Base::SHOULDER ? 0.0f : 1.0f; };
    Reached reached{
        .m_place = placeOf(to, mount, shoulder, upright),
        .m_holds = holdsOn(to),
        .m_rolls = to.m_isBar ? 1.0f : 0.0f,
        .m_slides = rotate(mount.m_body.rotation, rotate(mount[to.m_part].rotation, to.m_slides))};
    if (m_time < to.m_arrives && index > 0) {
        const Touch& from = touches[index - 1];
        const float gone = ease((m_time - to.m_leaves) / (to.m_arrives - to.m_leaves));
        const float bulge = std::sin(HALF_TURN * gone);
        reached.m_place = between(placeOf(from, mount, shoulder, upright), reached.m_place, gone);
        reached.m_place.translation = reached.m_place.translation + rotate(frame.rotation, to.m_over) * bulge;
        reached.m_holds = between(holdsOn(from), reached.m_holds, gone) * (1.0f - bulge);
        reached.m_rolls = between(from.m_isBar ? 1.0f : 0.0f, reached.m_rolls, gone);
        reached.m_out = to.m_out * bulge;
        reached.m_hangs = to.m_hangs * std::min(HANGS_SOON * bulge, 1.0f);
        const float opens = 1.0f - (m_time - to.m_leaves) / CLOSES;
        const float closes = 1.0f - (to.m_arrives - m_time) / CLOSES;
        reached.m_grasp = ease(from.m_closes ? opens : 0.0f) + ease(closes) * holdsOn(to);
    } else {
        reached.m_grasp = holdsOn(to);
    }
    return reached;
}

std::array<Vec3, 2> Rider::leanToReach(std::array<Reached, 2> hands) {
    const RiderMeasures& body = m_figure.measures();
    const Quat upright = uprightOf(m_pose.m_hips.rotation);
    const std::array<Vec3, 2> resting = m_figure.shoulders(m_pose);
    std::array<Vec3, 2> slid{};
    for (std::size_t side = 0; side < hands.size(); ++side) {
        const Vec3 way = m_figure.wristOf(side, hands[side].m_place).translation - resting[side];
        const float reach = body.m_arm + LEANS_BEFORE_SLIDING * body.m_trunk;
        slid[side] = hands[side].m_slides * slideToReach(way, hands[side].m_slides, reach);
        hands[side].m_place.translation = hands[side].m_place.translation + slid[side];
    }
    const Transform hips = m_pose.m_hips;
    const Vec3 back = m_pose.m_back;
    const float furthest = m_place.m_posture == Posture::FLOOR ? LEANS_ON_FLOOR : LEANS_AHEAD;
    const bool canMove = m_place.m_posture == Posture::BENCH && !(m_place.m_hands[1].m_slides == Vec3{});
    const float moves = canMove ? SLIDES_ALONG_BENCH : 0.0f;
    float forwards = 0.0f;
    float aside = 0.0f;
    float turned = 0.0f;
    for (int step = 0; step < BEND_STEPS; ++step) {
        const std::array<Vec3, 2> shoulders = m_figure.shoulders(m_pose);
        Vec3 missing{};
        float weight = 1.0e-4f;
        float turns = 0.0f;
        for (std::size_t side = 0; side < hands.size(); ++side) {
            const Vec3 way = m_figure.wristOf(side, hands[side].m_place).translation - shoulders[side];
            const float far = length(way);
            const float beyond = std::max(far - ARM_COMFORTABLE * body.m_arm, 0.0f) * hands[side].m_holds;
            missing = missing + way * (beyond * beyond / std::max(far, 1.0e-6f));
            weight += beyond;
            turns += side == 0 ? -beyond : beyond;
        }
        missing = rotate(conjugate(upright), missing * (1.0f / weight));
        forwards = std::clamp(forwards + missing.z / body.m_trunk, -LEANS_BACK, furthest);
        aside = std::clamp(aside + missing.x / body.m_trunk, -LEANS_ASIDE, LEANS_ASIDE);
        m_pose.m_hips = {
            .translation = hips.translation + rotate(upright, Z_AXIS) * (moves * std::max(forwards, 0.0f)),
            .rotation =
                normalize(hips.rotation * turnAbout(X_AXIS, 0.4f * forwards) * turnAbout(Z_AXIS, -0.3f * aside))};
        turned = std::clamp(turned + TURNS_TO_REACH * turns / body.m_trunk, -TURNS_TO_REACH, TURNS_TO_REACH);
        m_pose.m_back = {back.x + 0.6f * forwards, back.y + turned, back.z + 0.7f * aside};
    }
    return slid;
}

void Rider::rollOnBar(std::size_t side) {
    const Transform palm = m_held[side].m_place;
    const Vec3 bar = rotate(palm.rotation, X_AXIS);
    const Vec3 middle = palm.translation + rotate(palm.rotation, Z_AXIS) * m_place.m_hands[side].m_radius;
    const auto turned = [&](float rolled, float slanted) {
        const Quat turn = turnAbout(bar, rolled);
        return Transform{
            .translation = middle + rotate(turn, palm.translation - middle),
            .rotation = normalize(turn * palm.rotation * turnAbout(Z_AXIS, slanted))};
    };
    float rolled = 0.0f;
    float slanted = 0.0f;
    for (int step = 0; step < ROLL_STEPS; ++step) {
        m_pose.m_palms[side] = turned(rolled, slanted);
        const Vec3 forearm = m_figure.forearm(m_pose, side);
        const Vec3 fingers = rotate(turned(rolled, 0.0f).rotation, Y_AXIS);
        const Vec3 along = forearm - bar * dot(forearm, bar);
        const float angle = std::atan2(dot(cross(fingers, along), bar), dot(fingers, along));
        rolled = std::clamp(rolled + ROLL_SHARE * angle * dot(along, along), -ROLLS_FURTHEST, ROLLS_FURTHEST);
        slanted = std::clamp(-std::asin(std::clamp(dot(forearm, bar), -1.0f, 1.0f)), -SLANTS_FURTHEST, SLANTS_FURTHEST);
    }
    m_pose.m_palms[side] = turned(rolled * m_held[side].m_rolls, slanted * m_held[side].m_rolls);
}

void Rider::liftFoot(const Mount& mount, float seconds, Reached& foot) {
    const bool rides = m_doing == Doing::SITTING && length(mount.m_velocity) > STANDS_BELOW;
    const float step = seconds / LIFTS_FOOT;
    m_footUp = std::clamp(m_footUp + (rides ? step : -step), 0.0f, 1.0f);
    const Vehicles::FootHold& hold = m_place.m_feet[0];
    const Transform up = placeOf(
        {.m_base = Touch::Base::PART, .m_part = hold.m_part, .m_place = ballAt(hold)}, mount, {}, Quat::identity());
    const float share = ease(m_footUp);
    foot.m_place = between(foot.m_place, up, share);
    foot.m_place.translation =
        foot.m_place.translation + rotate(mount.m_body.rotation, X_AXIS) * (0.10f * std::sin(HALF_TURN * share));
}

void Rider::hold(const Mount& given, float seconds) {
    Mount mount = given;
    steerWithin(mount);
    const BodyKey key = m_plan.bodyAt(m_time);
    const float aboard = m_plan.m_seconds > 0.0f ? ease(m_time / (0.6f * m_plan.m_seconds)) : 1.0f;
    const Transform frame = between(m_beside, mount.m_body, aboard);
    const Quat heading = turnAbout(Y_AXIS, key.m_heading);

    const auto [pelvis, back] = sharedBend(key.m_bend + std::min(m_sway.m_amount.x, 0.0f) * aboard);
    const float side = key.m_side;
    const Quat level = uprightOf(frame.rotation);
    const Quat tilted = slerp(level, frame.rotation, aboard);
    m_pose.m_hips = {
        .translation = transformPoint(frame, key.m_hips) + Y_AXIS * (m_sway.m_amount.z * aboard),
        .rotation = normalize(tilted * heading * turnAbout(X_AXIS, pelvis) * turnAbout(Z_AXIS, -side))};
    m_pose.m_back = {back, 0.0f, m_sway.m_amount.y * aboard - STAYS_UPRIGHT * side};
    const Quat looks = slerp(level, frame.rotation, HEAD_TILTS * aboard);
    m_pose.m_head = normalize(looks * heading * turnAbout(X_AXIS, 0.30f * std::max(key.m_bend, 0.0f)));

    const Quat upright = uprightOf(m_pose.m_hips.rotation);
    const auto handsNow = [&]() {
        const std::array<Vec3, 2> shoulders = m_figure.shoulders(m_pose);
        std::array<Reached, 2> hands{};
        for (std::size_t hand = 0; hand < hands.size(); ++hand) {
            hands[hand] = reachedBy(m_plan.m_hands[hand], mount, frame, shoulders[hand], upright);
        }
        return hands;
    };
    m_held = handsNow();
    const float holdsBoth = std::min(m_held[0].m_holds, m_held[1].m_holds);
    const Vec3 line = rotate(conjugate(upright), m_held[0].m_place.translation - m_held[1].m_place.translation);
    const Part held = m_place.m_hands[0].m_part;
    const bool isOar = held == Part::OAR_LEFT || held == Part::OAR_RIGHT;
    const float twist = std::atan2(-line.z, std::max(line.x, 0.05f)) * (isOar ? PADDLES : TWISTS);
    if (m_place.m_posture != Posture::BENCH || isOar || m_wheel.m_widest > HALF_TURN) {
        const float furthest = isOar ? PADDLES_FURTHEST : TWISTS_FURTHEST;
        m_pose.m_back.y = std::clamp(twist, -furthest, furthest) * holdsBoth;
    }
    if (isOar && m_place.m_posture == Posture::BENCH) {
        const Vec3 middle = (m_held[0].m_place.translation + m_held[1].m_place.translation) * 0.5f;
        const float away = rotate(conjugate(upright), middle - m_pose.m_hips.translation).z - 0.32f;
        const float rows = std::clamp(ROWS * away, -ROWS_FURTHEST, ROWS_FURTHEST) * holdsBoth;
        m_pose.m_hips.rotation = normalize(m_pose.m_hips.rotation * turnAbout(X_AXIS, 0.6f * rows));
        m_pose.m_back.x += 0.4f * rows;
    }
    const std::array<Vec3, 2> slid = leanToReach(m_held);
    m_pose.m_back.x += std::max(m_sway.m_amount.x, 0.0f) * aboard;
    m_held = handsNow();
    for (std::size_t hand = 0; hand < m_held.size(); ++hand) {
        m_held[hand].m_place.translation = m_held[hand].m_place.translation + slid[hand];
    }

    for (std::size_t limb = 0; limb < 2; ++limb) {
        Reached foot = reachedBy(m_plan.m_feet[limb], mount, frame, {}, upright);
        if (limb == 0 && isStoodBeside(m_place)) {
            liftFoot(mount, seconds, foot);
        }
        m_pose.m_balls[limb] = foot.m_place;
        m_pose.m_kneesOut[limb] = m_plan.m_kneesOut * aboard + 0.08f + foot.m_out;
        m_pose.m_balls[limb].rotation = slerp(foot.m_place.rotation, m_figure.hangingFoot(m_pose, limb), foot.m_hangs);
        m_pose.m_palms[limb] = m_held[limb].m_place;
        const float raised = m_place.m_posture == Posture::SADDLE ? 0.75f : 0.45f;
        m_pose.m_elbowsOut[limb] = between(0.25f, raised, m_held[limb].m_holds);
        if (m_held[limb].m_rolls > 0.0f) {
            rollOnBar(limb);
        }
    }

    const float turns = isOar || m_wheel.m_widest <= 0.0f ? 0.0f : headingOf(mount[Part::STEERING_WHEEL].rotation);
    m_pose.m_head =
        normalize(turnAbout(Y_AXIS, std::clamp(LOOKS_INTO_TURN * turns, -0.5f, 0.5f) * holdsBoth) * m_pose.m_head);

    const Vec3& hips = m_pose.m_hips.translation;
    m_character.m_position = hips - Y_AXIS * m_figure.measures().m_hipsStanding;
    m_character.m_heading = headingOf(frame.rotation * heading);
    m_character.m_onTheSpot = false;
    const bool isSheltered = m_place.m_wayIn == WayIn::DOOR || m_place.m_wayIn == WayIn::LADDER;
    m_character.m_wind = isSheltered ? mount.m_velocity * aboard : Vec3{};
}

float Rider::share() const {
    return m_other == nullptr ? 1.0f : ease(m_time / TAKES_OVER);
}

Rider::Doing Rider::doing() const noexcept {
    return m_doing;
}

Part Rider::door() const noexcept {
    return m_place.m_door;
}

float Rider::doorOpen() const {
    return m_plan.doorAt(m_time);
}

const Creator::CharacterPlace& Rider::place() const noexcept {
    return m_character;
}

const Vehicles::DriverPlace& Rider::driverPlace() const noexcept {
    return m_place;
}

void Rider::sample(std::span<Transform> pose) const {
    const float own = share();
    std::vector<Transform> other;
    if (own < 1.0f) {
        other.assign(pose.begin(), pose.end());
        m_other->sample(other);
    }
    const Transform toCharacter =
        undone({.translation = m_character.m_position, .rotation = turnAbout(Y_AXIS, m_character.m_heading)});
    const auto seen = [&](const Transform& place) { return compose(toCharacter, place); };
    RiderPose held = m_pose;
    held.m_hips = seen(held.m_hips);
    held.m_head = normalize(toCharacter.rotation * held.m_head);
    for (std::size_t limb = 0; limb < 2; ++limb) {
        held.m_palms[limb] = seen(held.m_palms[limb]);
        held.m_balls[limb] = seen(held.m_balls[limb]);
    }
    m_figure.write(held, pose);
    for (std::size_t node = 0; node < other.size(); ++node) {
        pose[node] = between(other[node], pose[node], own);
    }
}

std::uint32_t Rider::momentIn(float) const {
    return 0;
}

void Rider::sampleMoment(std::uint32_t, std::span<Transform> pose) const {
    m_figure.free(pose);
}

float Rider::footing() const {
    return 1.0f;
}

std::array<Creator::SteeredHand, 2> Rider::hands() const {
    std::array<Creator::SteeredHand, 2> hands{};
    const float own = share();
    for (std::size_t side = 0; side < hands.size(); ++side) {
        const bool isAtDoor = m_place.m_wayIn == WayIn::DOOR && m_time < 0.85f * m_plan.m_seconds;
        hands[side] = {
            .m_share = own,
            .m_wrist = m_figure.wristOf(side, m_pose.m_palms[side]),
            .m_grasp = own * std::clamp(m_held[side].m_grasp, 0.0f, 1.0f),
            .m_fingers = isAtDoor && side == (m_place.m_side > 0.0f ? 0u : 1u) ? m_onHandle[side] : m_fingers[side]};
    }
    return hands;
}

std::array<Creator::SteeredFoot, 2> Rider::feet() const {
    const float own = share();
    return {
        Creator::SteeredFoot{.m_share = own, .m_ball = m_pose.m_balls[0]},
        Creator::SteeredFoot{.m_share = own, .m_ball = m_pose.m_balls[1]}};
}

}  // namespace MakersDozen::Riding
