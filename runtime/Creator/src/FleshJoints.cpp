#include "MakersDozen/Creator/FleshJoints.h"

#include <algorithm>
#include <string_view>

#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Turns.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";

}  // namespace

std::unique_ptr<FleshJoints> FleshJoints::create(const ArrayFile& body, std::span<const std::int16_t> parents) {
    const auto drivers = body.array<std::int16_t>("fleshDrivers");
    const auto polynomials = body.array<float>("fleshPolynomials");
    const auto limbs = body.array<std::uint8_t>("fleshLimbs");
    const std::size_t count = drivers.size() / (DRIVERS * 2);
    const std::size_t first = parents.size() - std::min(count, parents.size());
    const auto isBone = [&](std::int16_t joint) { return joint < static_cast<std::int16_t>(first); };
    if (count == 0 || first == 0 || polynomials.size() != count * TERMS * VALUES || limbs.size() != count * first ||
        !std::ranges::all_of(drivers, isBone) || !std::ranges::all_of(parents.subspan(first), isBone)) {
        JUNK_LOG_ERROR(TAG, "createFleshJointsFailed: reason=arraysDisagree");
        return nullptr;
    }
    std::unique_ptr<FleshJoints> joints(new FleshJoints());
    joints->m_first = first;
    joints->m_limbs.assign(limbs.begin(), limbs.end());
    joints->m_carriers.resize(count);
    for (std::size_t index = 0; index < count; ++index) {
        Carrier& carrier = joints->m_carriers[index];
        carrier.m_parent = static_cast<std::size_t>(parents[first + index]);
        for (std::size_t driver = 0; driver < DRIVERS; ++driver) {
            const std::size_t at = (index * DRIVERS + driver) * 2;
            if (drivers[at] < 0 || drivers[at + 1] < 0) {
                break;
            }
            carrier.m_drivers[carrier.m_driverCount++] = {
                static_cast<std::size_t>(drivers[at]), static_cast<std::size_t>(drivers[at + 1])};
        }
        for (std::size_t term = 0; term < TERMS; ++term) {
            std::ranges::copy(
                polynomials.subspan((index * TERMS + term) * VALUES, VALUES), carrier.m_polynomial[term].begin());
        }
    }
    return joints;
}

std::size_t FleshJoints::first() const noexcept {
    return m_first;
}

void FleshJoints::carry(
    std::span<const Transform> globals,
    std::span<const Vec3> rest,
    float scale,
    std::span<Transform> locals) const {
    for (std::size_t index = 0; index < m_carriers.size(); ++index) {
        const Carrier& carrier = m_carriers[index];
        std::array<float, DRIVERS * 3> ways{};
        for (std::size_t driver = 0; driver < carrier.m_driverCount; ++driver) {
            const Quat turned = conjugate(globals[carrier.m_drivers[driver].m_against].rotation) *
                                globals[carrier.m_drivers[driver].m_joint].rotation;
            const float sign = turned.w < 0.0f ? -1.0f : 1.0f;
            ways[driver * 3] = turned.x * sign;
            ways[driver * 3 + 1] = turned.y * sign;
            ways[driver * 3 + 2] = turned.z * sign;
        }
        std::array<float, VALUES> does{};
        const auto add = [&](std::size_t term, float amount) {
            for (std::size_t value = 0; value < VALUES; ++value) {
                does[value] += carrier.m_polynomial[term][value] * amount;
            }
        };
        const std::size_t used = carrier.m_driverCount * 3;
        std::size_t term = 0;
        for (std::size_t way = 0; way < used; ++way) {
            add(term++, ways[way]);
        }
        for (std::size_t way = 0; way < used; ++way) {
            for (std::size_t other = way; other < used; ++other) {
                add(term++, ways[way] * ways[other]);
            }
        }
        const std::size_t joint = m_first + index;
        locals[joint] = {
            .translation = rest[joint] - rest[carrier.m_parent] + Vec3{does[3], does[4], does[5]} * scale,
            .rotation = turnBy(Vec3{does[0], does[1], does[2]})};
    }
}

float FleshJoints::shareOf(std::size_t joint, std::size_t bone) const {
    if (joint < m_first) {
        return joint == bone ? 1.0f : 0.0f;
    }
    return bone < m_first ? static_cast<float>(m_limbs[(joint - m_first) * m_first + bone]) / 255.0f : 0.0f;
}

}  // namespace MakersDozen::Creator
