#include "Traction.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Driving {

namespace Physics = Junk::Physics;

namespace {

constexpr float GRAVITY = 9.81f;
/// How much of the pull that would lift the front wheels a rider uses.
constexpr float SHARE = 0.80f;
/// How hard a tyre pulls just before it spins, against the weight on it.
constexpr float GRIP = 1.02f;

}  // namespace

Traction::Traction(const Physics::VehicleDesc& desc) {
    const Junk::Core::Vec3 middle = desc.m_chassis.centerOfMass();
    const Physics::WheelDesc& last = desc.m_wheels.back();
    const float base = desc.m_wheels.front().m_position.z - last.m_position.z;
    const float ahead = (middle.z - last.m_position.z) / base;
    const float moved = middle.y / base;
    const float grip = GRIP * std::sqrt(last.m_grip);
    const float slides = desc.m_axles.front().m_driven ? grip * ahead / (0.5f + grip * moved)
                                                       : grip * (1.0f - ahead) / std::max(1.0f - grip * moved, 0.1f);
    m_atWheels = std::min(SHARE * ahead / moved, slides) * desc.m_mass * GRAVITY * last.m_radius;
    std::ranges::transform(
        desc.m_gearRatios, std::back_inserter(m_ratios), [&](float ratio) { return ratio * desc.m_differentialRatio; });
}

float Traction::mostTorque(int gear) const noexcept {
    if (gear < 1 || static_cast<std::size_t>(gear) > m_ratios.size()) {
        return std::numeric_limits<float>::max();
    }
    return m_atWheels / m_ratios[static_cast<std::size_t>(gear) - 1];
}

}  // namespace MakersDozen::Driving
