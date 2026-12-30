#pragma once

#include <cstdint>

#include "MakersDozen/Driving/EngineCondition.h"

namespace MakersDozen::Driving {

/// What an engine gives at most.
struct EngineLimits {
    /// In newton metres and turns a minute, as the physics has them.
    float m_torque = 300.0f;
    float m_maxRpm = 6400.0f;
    /// What it pushes the vehicle with, in watts.
    float m_power = 110.0e3f;
    /// The torque that it takes to turn the engine itself, in newton metres for each radian a second.
    float m_friction = 0.0f;
    /// The speed, in metres a second, at which it no longer drives the vehicle on.
    float m_topSpeed = 69.0f;
};

/// Holds an engine to its limits and has it suffer from its damage: a leaking radiator lets it get hot under load, it
/// misfires, saves itself with little power when it is too hot, and wears out when it is driven on all the same.
class Engine final {
public:
    explicit Engine(const EngineLimits& limits) noexcept;

    /// How far the throttle opens in the end when the driver opens it by `wanted`, from 0 to 1, while the engine turns
    /// at `rpm` and the vehicle goes at `speed` metres a second.
    [[nodiscard]] float throttle(float wanted, float rpm, float speed) const noexcept;

    /// What it gives at most while it turns at `rpm`, in newton metres.
    [[nodiscard]] float torqueAt(float rpm) const noexcept;

    /// Runs for `seconds` with `damage`, from 0 to 1, and the throttle open by `opened` of what it may. Returns how
    /// much more damaged it is after that.
    [[nodiscard]] float run(float seconds, float damage, float opened) noexcept;

    /// Makes it as new and cool.
    void repair() noexcept;

    [[nodiscard]] const EngineCondition& condition() const noexcept;

private:
    EngineLimits m_limits;
    EngineCondition m_condition;
    /// How long it has run, in seconds, and whether it misfires now.
    float m_seconds = 0.0f;
    bool m_misfires = false;
};

}  // namespace MakersDozen::Driving
