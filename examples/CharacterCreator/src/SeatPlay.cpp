#include "SeatPlay.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include "Junk/Animation/PathForecast.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Riding/Boarding.h"
#include "StandingFeet.h"

namespace MakersDozen::CharacterCreator {

namespace {

using Driving::Obstacle;
using Driving::ObstacleKind;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
/// How close to a bench someone can sit down on it, in metres.
constexpr float NEAR = 1.1f;
/// How far from the ends of a bench people sit, and how far ahead of its middle the hips are.
constexpr float FROM_END = 0.35f;
constexpr float SITS_AHEAD = 0.04f;
/// How little a player asks for that lets the character stay as it is.
constexpr float STAYS = 0.2f;

/// `place` in the space of `seat`.
Vec3 seenFrom(const Obstacle& seat, const Vec3& place) {
    return rotate(Quat::fromAxisAngle(UP, -seat.m_heading), place - seat.m_position);
}

/// How far `place`, in the space of a bench, is from it on the floor.
float distanceTo(const Vec3& place) {
    return std::hypot(
        std::max(std::abs(place.x) - 0.5f * Driving::BENCH_WIDTH, 0.0f),
        std::max(std::abs(place.z) - 0.5f * Driving::BENCH_DEPTH, 0.0f));
}

}  // namespace

SeatPlay::SeatPlay(const Surroundings& surroundings) : m_surroundings(surroundings) {
}

void SeatPlay::layOut(std::span<const Obstacle> obstacles) {
    m_seats.clear();
    std::ranges::copy_if(obstacles, std::back_inserter(m_seats), [](const Obstacle& obstacle) {
        return obstacle.m_kind == ObstacleKind::BENCH;
    });
    leaveAtOnce();
}

void SeatPlay::leaveAtOnce() {
    m_state = State::FAR;
    m_approach.reset();
    report();
}

std::optional<Obstacle> SeatPlay::seatNear(const Vec3& place) const {
    std::optional<Obstacle> nearest;
    float least = NEAR;
    for (const Obstacle& seat : m_seats) {
        const Vec3 seen = seenFrom(seat, place);
        if (const float far = distanceTo(seen); far < least && std::abs(seen.y) < Driving::BENCH_HEIGHT) {
            least = far;
            nearest = seat;
            const float furthest = 0.5f * Driving::BENCH_WIDTH - FROM_END;
            const Vec3 spot{std::clamp(seen.x, -furthest, furthest), 0.0f, SITS_AHEAD};
            nearest->m_position = seat.m_position + rotate(Quat::fromAxisAngle(UP, seat.m_heading), spot);
        }
    }
    return nearest;
}

Roaming::RoamWish SeatPlay::steer(const Roaming::RoamWish& wish, bool uses, Roaming::Roamer& roamer, float seconds) {
    if (m_state == State::TAKEN) {
        if (uses || wish.m_jumps || length(wish.m_way) > STAYS) {
            m_sitter->leave(m_seat, roamer.standing(), roamer);
            m_state = State::LEFT;
        }
        return {};
    }
    if (m_state == State::LEFT) {
        return {};
    }
    if (m_state == State::APPROACHED && (length(wish.m_way) > STAYS || wish.m_jumps)) {
        m_approach.reset();
        m_state = State::NEAR;
    }
    if (m_state != State::APPROACHED) {
        const std::optional<Obstacle> seat =
            roamer.doing() == Roaming::Doing::GOING ? seatNear(roamer.standing().m_place) : std::nullopt;
        m_state = seat.has_value() ? State::NEAR : State::FAR;
        if (seat.has_value() && uses) {
            m_seat = {
                .m_body = {.translation = seat->m_position, .rotation = Quat::fromAxisAngle(UP, seat->m_heading)}};
            m_sitter = std::make_unique<Riding::Rider>(
                m_surroundings.m_figure,
                Riding::seatPlaceOf(m_surroundings.m_figure.measures(), Driving::BENCH_HEIGHT));
            const Junk::Animation::Standing spot = m_sitter->spot(0.0f);
            m_approach.emplace(
                Junk::Animation::Standing{
                    .m_place = transformPoint(m_seat.m_body, spot.m_place),
                    .m_heading = seat->m_heading + spot.m_heading},
                Roaming::Footprint{
                    .m_middle = seat->m_position,
                    .m_heading = seat->m_heading,
                    .m_halfAcross = Driving::BENCH_WIDTH,
                    .m_halfAlong = 0.5f * Driving::BENCH_DEPTH});
            m_state = State::APPROACHED;
        }
    }
    if (m_state != State::APPROACHED) {
        return wish;
    }
    const Roaming::RoamWish does = m_approach->advance(roamer.standing(), roamer.velocity(), seconds);
    if (m_approach->isThere()) {
        sitDown(roamer);
        return {.m_facing = roamer.standing().m_heading};
    }
    if (m_approach->hasFailed()) {
        m_approach.reset();
        m_state = State::NEAR;
        return {};
    }
    return does;
}

void SeatPlay::sitDown(const Roaming::Roamer& roamer) {
    m_sitter->board(
        m_seat,
        roamer.standing(),
        standingFeet(m_surroundings.m_figure, m_surroundings.m_space, m_surroundings.m_animator, roamer.place()),
        roamer);
    m_surroundings.m_animator.steer(*m_sitter, roamer.floor());
    m_approach.reset();
    m_state = State::TAKEN;
}

void SeatPlay::advance(float seconds, const Roaming::Roamer& roamer) {
    if (isTaken()) {
        m_sitter->advance(seconds, m_seat);
        if (m_state == State::LEFT && m_sitter->doing() == Riding::Rider::Doing::GONE) {
            m_surroundings.m_animator.steer(roamer, roamer.floor());
            m_state = State::NEAR;
        }
    }
    report();
}

bool SeatPlay::isWithinReach() const noexcept {
    return m_state == State::NEAR;
}

bool SeatPlay::isTaken() const noexcept {
    return m_state == State::TAKEN || m_state == State::LEFT;
}

const Creator::CharacterPlace& SeatPlay::sitter() const noexcept {
    return m_sitter->place();
}

void SeatPlay::report() {
    const auto word = [this] {
        switch (m_state) {
            case State::FAR:
                break;
            case State::NEAR:
                return "near";
            case State::TAKEN:
                return "taken";
            case State::APPROACHED:
            case State::LEFT:
                return "moving";
        }
        return "far";
    };
    if (std::string now = word(); now != m_reported) {
        m_reported = std::move(now);
        m_surroundings.m_port.report("seat", m_reported);
    }
}

}  // namespace MakersDozen::CharacterCreator
