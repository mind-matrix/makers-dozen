#include "WeaponPlay.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <utility>

#include "Junk/Core/Quat.h"
#include "Junk/Physics/PhysicsTypes.h"

namespace MakersDozen::CharacterCreator {

namespace {

using Driving::MarkKind;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Junk::Physics::RayHit;

constexpr float DEGREE = std::numbers::pi_v<float> / 180.0f;
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 FORWARD{0.0f, 0.0f, 1.0f};
/// Half the size of a table and how high it is, in metres.
constexpr float TABLE_ACROSS = 0.75f;
constexpr float TABLE_ALONG = 0.32f;
constexpr float TABLE_HIGH = 0.90f;
/// How far from the middle of the table the character stands, and where the grip of the weapon then is: how far ahead
/// and to the right for someone of the usual size, and how high the weapon is over the table. The moves that pick
/// weapons up are made for that.
constexpr float STANDS_OFF = 0.57f;
constexpr float LIES_AHEAD = 0.48f;
constexpr float LIES_ASIDE = -0.10f;
constexpr float LIES_OVER = 0.022f;
/// Between which sizes of characters, against the usual one, the weapon still lies on the table like that.
constexpr float LEAST_SIZE = 0.75f;
constexpr float MOST_SIZE = 1.15f;
/// How a sword lies, and what has a barrel, in degrees to the left.
constexpr float SWORD_TURNED = 115.0f;
constexpr float BARREL_TURNED = 12.0f;
/// From how far away the character walks up to the weapon, in metres.
constexpr float NEAR = 2.6f;
/// How far the player can push the controls before the character gives up walking to the weapon.
constexpr float STAYS = 0.3f;
/// How quickly the character turns to what it aims at, in one over seconds.
constexpr float TURNS_TO_AIM = 3.5f;
constexpr float SIGHT = 60.0f;
/// How high the middle of a target is and how wide it is, in metres, and how much farther beside it for each metre
/// away the player can aim and still hit it.
constexpr float TARGET_HIGH = 1.30f;
constexpr float TARGET_WIDE = 0.45f;
constexpr float FORGIVES = 0.018f;
/// How far to the side of where the player looks a target is still likely meant, in radians, and how many of those each
/// metre away counts as.
constexpr float LIKELY = 0.6f;
constexpr float FAR_COUNTS = 0.012f;
/// How hard shots and strokes push, in newton seconds.
constexpr float SHOT_PUSHES = 11.0f;
constexpr float STROKE_PUSHES = 16.0f;
/// How far off the goal a barrel may still point for the shot to go there, as a cosine.
constexpr float POINTS_THERE = 0.94f;
/// How far the end of a blade goes from one picture to the next in a stroke, in metres.
constexpr float STROKE = 0.03f;

std::string_view wordFor(WeaponState state, bool isNear) {
    switch (state) {
        case WeaponState::LIES:
            return isNear ? "near" : "far";
        case WeaponState::FETCHED:
            return "fetched";
        case WeaponState::HELD:
            return "held";
        case WeaponState::RAISED:
            return "raised";
        case WeaponState::STOWED:
            return "stowed";
    }
    return "far";
}

/// How a weapon lies on a table: a blade flat, a barrel to the front and on its left side.
Quat lying(const Weapon& weapon) {
    if (!weapon.shoots()) {
        return Quat::fromAxisAngle(UP, SWORD_TURNED * DEGREE) * Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 90.0f * DEGREE);
    }
    return Quat::fromAxisAngle(UP, BARREL_TURNED * DEGREE) * Quat::fromAxisAngle(FORWARD, -90.0f * DEGREE);
}

}  // namespace

WeaponPlay::WeaponPlay(const Surroundings& surroundings) : m_surroundings(surroundings) {
}

WeaponPlay::~WeaponPlay() {
    m_surroundings.m_items.bring("none", m_surroundings.m_animator, m_surroundings.m_model);
}

Junk::Animation::Standing WeaponPlay::before() const {
    const Quat turn = Quat::fromAxisAngle(UP, m_table.m_heading);
    return {.m_place = m_table.m_position - rotate(turn, FORWARD * STANDS_OFF), .m_heading = m_table.m_heading};
}

void WeaponPlay::layOut(const Driving::Obstacle& table, std::vector<Driving::Obstacle> targets) {
    m_table = table;
    m_targets = std::move(targets);
    const std::span<const Weapon> all = weapons();
    std::size_t next = std::uniform_int_distribution<std::size_t>(0, all.size() - 1)(m_random);
    if (m_handling.has_value() && all[next].m_name == m_handling->weapon().m_name) {
        next = (next + 1) % all.size();
    }
    m_handling.emplace(all[next]);
    m_approach.reset();
    m_blade.reset();
    m_isTucked = false;
    m_aims = 0.0f;
    m_reported.clear();

    const Quat turn = Quat::fromAxisAngle(UP, m_table.m_heading);
    const float size = std::clamp(m_surroundings.m_animator.legScale(), LEAST_SIZE, MOST_SIZE);
    const Vec3 ahead{LIES_ASIDE * size, TABLE_HIGH + LIES_OVER, LIES_AHEAD * size};
    m_surroundings.m_items.layOut(
        all[next].m_name,
        {.translation = before().m_place + rotate(turn, ahead), .rotation = turn * lying(all[next])},
        m_surroundings.m_animator,
        m_surroundings.m_model);
}

void WeaponPlay::putAside(bool isAside) {
    const bool isInHand = m_handling->state() == WeaponState::HELD || isAiming();
    if (isAside && isInHand && !m_isTucked) {
        m_surroundings.m_items.tuckAway(m_surroundings.m_animator);
        m_isTucked = true;
    } else if (m_isTucked && !isAside) {
        m_surroundings.m_items.takeOut(m_surroundings.m_animator);
        m_isTucked = false;
    }
}

bool WeaponPlay::isNear(const Roaming::Roamer& roamer) const {
    return length(roamer.standing().m_place - before().m_place) < NEAR;
}

bool WeaponPlay::isAiming() const noexcept {
    return m_handling->state() == WeaponState::RAISED;
}

Roaming::RoamWish WeaponPlay::steer(
    const Roaming::RoamWish& wish,
    const WeaponWish& weapon,
    const Roaming::Roamer& roamer,
    const Roaming::FollowCamera& camera,
    float seconds) {
    ItemStage& items = m_surroundings.m_items;
    const Roaming::Action* const action = roamer.doing() == Roaming::Doing::ACTING ? roamer.action() : nullptr;
    const bool climbs =
        action != nullptr &&
        (action->m_kind == Roaming::ActionKind::ROLL ||
         std::ranges::any_of(action->m_holds, [](const Roaming::ActionHold& hold) { return hold.m_last > 0; }));
    putAside(climbs);

    Roaming::RoamWish does = wish;
    if (m_approach.has_value()) {
        does = m_approach->advance(roamer.standing(), roamer.velocity(), seconds);
        if (length(wish.m_way) > STAYS || wish.m_jumps) {
            m_handling->leave();
        }
    }
    const bool near = isNear(roamer);
    const std::string_view move = m_handling->advance(
        weapon,
        {.m_isOut = items.items() != nullptr,
         .m_isNear = near && roamer.doing() == Roaming::Doing::GOING,
         .m_isThere = m_approach.has_value() && m_approach->isThere(),
         .m_isLost = m_approach.has_value() && m_approach->hasFailed(),
         .m_isMoving = items.isMoving(),
         .m_climbs = climbs},
        seconds);
    if (m_handling->state() == WeaponState::FETCHED && !m_approach.has_value()) {
        m_approach.emplace(
            before(),
            Roaming::Footprint{
                .m_middle = m_table.m_position,
                .m_heading = m_table.m_heading,
                .m_halfAcross = TABLE_ACROSS,
                .m_halfAlong = TABLE_ALONG});
    } else if (m_handling->state() == WeaponState::LIES) {
        m_approach.reset();
    }
    if (!move.empty()) {
        items.perform(move, m_surroundings.m_animator);
        m_hasHit = false;
    } else if (m_handling->state() == WeaponState::HELD && !items.isMoving()) {
        m_approach.reset();
    }
    report(near);

    if (m_approach.has_value() && m_handling->state() == WeaponState::HELD) {
        return {.m_facing = m_approach->goal().m_heading};
    }
    if (isAiming()) {
        does.m_runs = false;
        does.m_jumps = false;
        does.m_facing = camera.heading();
    }
    return does;
}

void WeaponPlay::report(bool isNear) {
    if (m_surroundings.m_items.items() == nullptr) {
        return;
    }
    std::string now =
        std::string(m_handling->weapon().m_name) + ' ' + std::string(wordFor(m_handling->state(), isNear));
    if (now != m_reported) {
        m_reported = std::move(now);
        m_surroundings.m_port.report("weapon", m_reported);
    }
}

Vec3 WeaponPlay::seenIn(const Roaming::FollowCamera& camera, const Roaming::Roamer& roamer) const {
    const Transform eye = camera.transform();
    const Vec3 way = rotate(eye.rotation, Vec3{0.0f, 0.0f, -1.0f});
    const Vec3 chest = roamer.standing().m_place + UP;
    const Vec3 from = eye.translation + way * std::max(dot(chest - eye.translation, way), 0.0f);
    const std::optional<RayHit> hit = m_surroundings.m_world.castRay(from, way * SIGHT, roamer.filter());
    const float free = hit.has_value() ? hit->m_fraction * SIGHT : SIGHT;
    for (const Driving::Obstacle& target : m_targets) {
        const Vec3 middle = target.m_position + UP * TARGET_HIGH;
        const float away = dot(middle - from, way);
        const Vec3 off = from + way * away - middle;
        const float beside = length(off);
        if (away > 0.0f && away < free + TARGET_WIDE && beside < TARGET_WIDE + FORGIVES * away) {
            return middle + off * std::min(0.85f * TARGET_WIDE / std::max(beside, 0.001f), 1.0f);
        }
    }
    return from + way * free;
}

std::optional<Vec3> WeaponPlay::likelyTarget(const Roaming::Roamer& roamer, const Roaming::FollowCamera& camera) const {
    const Vec3 eyes = roamer.standing().m_place + UP * TARGET_HIGH;
    std::optional<Vec3> likely;
    float least = LIKELY;
    for (const Driving::Obstacle& target : m_targets) {
        const Vec3 way = target.m_position + UP * TARGET_HIGH - eyes;
        const float aside =
            std::abs(std::remainder(std::atan2(way.x, way.z) - camera.heading(), 2.0f * std::numbers::pi_v<float>));
        const float unlikely = aside + FAR_COUNTS * length(way);
        const std::optional<RayHit> hit = m_surroundings.m_world.castRay(eyes, way, roamer.filter());
        const bool isHidden = hit.has_value() && (1.0f - hit->m_fraction) * length(way) > TARGET_WIDE;
        if (unlikely < least && !isHidden) {
            least = unlikely;
            likely = eyes + way;
        }
    }
    return likely;
}

std::optional<Vec3> WeaponPlay::pointOfInterest(const Roaming::Roamer& roamer) const {
    if (isAiming()) {
        return m_aimsAt;
    }
    const Creator::CharacterItems* const items = m_surroundings.m_items.items();
    if (items == nullptr || !isNear(roamer) ||
        (m_handling->state() != WeaponState::LIES && m_handling->state() != WeaponState::FETCHED)) {
        return std::nullopt;
    }
    const std::optional<Junk::Core::Transform> weapon = items->whereIs(m_handling->weapon().m_name);
    return weapon.has_value() ? std::optional(weapon->translation) : std::nullopt;
}

void WeaponPlay::aim(const Roaming::Roamer& roamer, const Roaming::FollowCamera& camera, float seconds) {
    const bool aims = isAiming() && !m_isTucked;
    m_aims = std::clamp(m_aims + (aims ? seconds : -seconds) * TURNS_TO_AIM, 0.0f, 1.0f);
    if (aims) {
        m_aimsAt = seenIn(camera, roamer);
    }
    if (Creator::CharacterItems* const items = m_surroundings.m_items.items(); items != nullptr) {
        const Weapon& weapon = m_handling->weapon();
        const float eased = m_aims * m_aims * (3.0f - 2.0f * m_aims);
        items->aim(weapon.m_name, weapon.m_mark, m_aimsAt, weapon.shoots() ? eased : 0.0f);
    }
}

void WeaponPlay::strike(const Roaming::Roamer& roamer) {
    if (m_surroundings.m_items.items() == nullptr) {
        return;
    }
    if (!m_handling->weapon().shoots()) {
        sweep(roamer);
        return;
    }
    const std::span<const Junk::Animation::FiredEvent> fired = m_surroundings.m_animator.player().firedEvents();
    if (std::ranges::any_of(
            fired, [](const Junk::Animation::FiredEvent& event) { return event.m_event->m_name == "fire"; })) {
        shoot(roamer);
    }
}

void WeaponPlay::shoot(const Roaming::Roamer& roamer) {
    const Weapon& weapon = m_handling->weapon();
    const std::optional<Transform> muzzle = m_surroundings.m_items.items()->whereIs(weapon.m_name, weapon.m_mark);
    if (!muzzle.has_value()) {
        return;
    }
    const Vec3 barrel = rotate(muzzle->rotation, FORWARD);
    const Vec3 wanted = normalize(m_aimsAt - muzzle->translation);
    const Vec3 way = dot(barrel, wanted) > POINTS_THERE ? wanted : barrel;
    const std::optional<RayHit> hit = m_surroundings.m_world.castRay(muzzle->translation, way * SIGHT, roamer.filter());
    m_surroundings.m_course.showShot(
        muzzle->translation, hit.has_value() ? hit->m_point : muzzle->translation + way * SIGHT);
    if (hit.has_value()) {
        this->hit(
            {.m_mark = MarkKind::HOLE,
             .m_body = hit->m_body,
             .m_point = hit->m_point,
             .m_normal = hit->m_normal,
             .m_push = way * SHOT_PUSHES});
    }
}

void WeaponPlay::sweep(const Roaming::Roamer& roamer) {
    const Weapon& weapon = m_handling->weapon();
    const Creator::CharacterItems& items = *m_surroundings.m_items.items();
    const std::optional<Transform> grip = items.whereIs(weapon.m_name);
    const std::optional<Transform> point = items.whereIs(weapon.m_name, weapon.m_mark);
    if (!grip.has_value() || !point.has_value() || !m_surroundings.m_items.isMoving()) {
        m_blade.reset();
        return;
    }
    const std::array<Vec3, 2> now{point->translation, (grip->translation + point->translation) * 0.5f};
    const std::optional<std::array<Vec3, 2>> before = std::exchange(m_blade, now);
    if (!before.has_value() || m_hasHit || m_handling->state() != WeaponState::HELD ||
        length(now[0] - (*before)[0]) < STROKE) {
        return;
    }
    const Vec3 went = now[0] - (*before)[0];
    const std::array<std::pair<Vec3, Vec3>, 3> ways{{
        {(*before)[0], now[0]},
        {(*before)[1], now[1]},
        {now[1], now[0]},
    }};
    for (const auto& [from, to] : ways) {
        const std::optional<RayHit> hit = m_surroundings.m_world.castRay(from, to - from, roamer.filter());
        if (hit.has_value()) {
            m_hasHit = true;
            this->hit(
                {.m_mark = MarkKind::CUT,
                 .m_body = hit->m_body,
                 .m_point = hit->m_point,
                 .m_normal = hit->m_normal,
                 .m_along = went,
                 .m_push = normalize(went) * STROKE_PUSHES});
            return;
        }
    }
}

void WeaponPlay::hit(const Driving::Blow& blow) {
    const std::optional<Driving::BlowHit> struck = m_surroundings.m_course.strike(blow);
    if (struck.has_value() && struck->m_kind == Driving::ObstacleKind::TARGET) {
        m_surroundings.m_port.report("struck", std::to_string(Driving::targetPoints(struck->m_place)));
    }
}

}  // namespace MakersDozen::CharacterCreator
