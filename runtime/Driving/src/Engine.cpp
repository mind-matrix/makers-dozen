#include "Engine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace MakersDozen::Driving {
namespace {

/// The turning speed in radians a second of one turn a minute.
constexpr float PER_RPM = std::numbers::pi_v<float> / 30.0f;
/// The torque of an engine at rest, at its best and at its highest speed, against its most, and the share of the
/// highest speed at which it is best, as the physics has them.
constexpr float TORQUE_AT_ENDS = 0.8f;
constexpr float BEST_SPEED = 0.66f;
/// How close to its top speed the vehicle is when the engine begins to hold back, in metres a second, and how far
/// beyond it when it no longer pulls.
constexpr float HOLDS_BACK = 0.5f;
/// How much of its power a nearly wrecked engine has lost, and how much an engine has left that saves itself.
constexpr float LOST_POWER = 0.5f;
constexpr float SAVING_POWER = 0.35f;
/// How damaged an engine is when it begins to lose coolant, and when it has lost all of it.
constexpr float LEAKS_FROM = 0.2f;
constexpr float DRY_FROM = 0.8f;
/// How hot the coolant is, in degrees Celsius, how much hotter an engine without any gets while it idles, and how much
/// more at full throttle.
constexpr float WARM = 90.0f;
constexpr float IDLE_HEAT = 35.0f;
constexpr float LOAD_HEAT = 110.0f;
/// How long the heat takes to follow, in seconds.
constexpr float HEATING_SECONDS = 25.0f;
/// How hot an engine is when it begins to save itself, when it stops doing so, and when it wears out.
constexpr float TOO_HOT = 120.0f;
constexpr float COOL_AGAIN = 110.0f;
constexpr float BOILING = 130.0f;
/// How much of an engine is worn out in a second for each degree beyond that.
constexpr float WEAR = 0.0004f;
/// How damaged an engine is when it begins to misfire, how often it then misses in the end, and for how long.
constexpr float MISFIRES_FROM = 0.35f;
constexpr float MOST_MISFIRES = 0.45f;
constexpr float MISFIRE_SECONDS = 0.15f;

/// How far `value` is on its way from `from` to `to`.
float progress(float value, float from, float to) noexcept {
    return std::clamp((value - from) / (to - from), 0.0f, 1.0f);
}

/// A number from 0 to 1 that belongs to the moment `moment`.
float chanceOf(std::uint32_t moment) noexcept {
    std::uint32_t bits = moment * 0x9E3779B1U;
    bits = (bits ^ (bits >> 15U)) * 0x85EBCA77U;
    return static_cast<float>((bits ^ (bits >> 13U)) >> 8U) / 16777215.0f;
}

}  // namespace

Engine::Engine(const EngineLimits& limits) noexcept : m_limits(limits) {
}

float Engine::throttle(float wanted, float rpm, float speed) const noexcept {
    if (m_condition.m_power <= 0.0f || m_misfires) {
        return 0.0f;
    }
    const float turning = std::max(rpm, 1.0f) * PER_RPM;
    const float needed = m_limits.m_power * m_condition.m_power / turning + m_limits.m_friction * turning;
    const float most = std::min(needed / torqueAt(rpm), m_condition.m_power);
    const float pulls = progress(speed, m_limits.m_topSpeed + HOLDS_BACK, m_limits.m_topSpeed - HOLDS_BACK);
    return std::clamp(wanted, 0.0f, 1.0f) * most * pulls;
}

float Engine::torqueAt(float rpm) const noexcept {
    const float share = rpm / m_limits.m_maxRpm;
    const float off = share < BEST_SPEED ? 1.0f - share / BEST_SPEED : (share - BEST_SPEED) / (1.0f - BEST_SPEED);
    return m_limits.m_torque * std::lerp(1.0f, TORQUE_AT_ENDS, std::clamp(off, 0.0f, 1.0f));
}

float Engine::run(float seconds, float damage, float opened) noexcept {
    EngineCondition& now = m_condition;
    const float leak = progress(damage, LEAKS_FROM, DRY_FROM);
    const bool runs = damage < 1.0f;
    const float heat = runs ? leak * (IDLE_HEAT + LOAD_HEAT * std::clamp(opened, 0.0f, 1.0f) * now.m_power) : 0.0f;
    now.m_temperature += (WARM + heat - now.m_temperature) * (1.0f - std::exp(-seconds / HEATING_SECONDS));
    now.m_isOverheated = now.m_temperature > (now.m_isOverheated ? COOL_AGAIN : TOO_HOT);
    const float wear = runs ? std::max(now.m_temperature - BOILING, 0.0f) * WEAR * seconds : 0.0f;
    now.m_damage = std::min(damage + wear, 1.0f);
    now.m_power =
        now.m_damage >= 1.0f ? 0.0f : (1.0f - LOST_POWER * now.m_damage) * (now.m_isOverheated ? SAVING_POWER : 1.0f);
    m_seconds += seconds;
    const auto moment = static_cast<std::uint32_t>(m_seconds / MISFIRE_SECONDS);
    m_misfires = chanceOf(moment) < MOST_MISFIRES * progress(now.m_damage, MISFIRES_FROM, 1.0f);
    return now.m_damage - damage;
}

void Engine::repair() noexcept {
    m_condition = {};
    m_misfires = false;
}

const EngineCondition& Engine::condition() const noexcept {
    return m_condition;
}

}  // namespace MakersDozen::Driving
