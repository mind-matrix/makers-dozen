#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ClothMotion.h"

namespace MakersDozen::Creator {

/// A sleeve that is pushed up the forearm to bare the wrist, such as for a watch.
class PushedSleeve final {
public:
    /// A sleeve around `forearm`, from the elbow to the wrist, that ends `end` metres from the elbow at most.
    PushedSleeve(const ClothLimb& forearm, float end);

    /// Whether `point` is on the arm beyond where the sleeve ends.
    [[nodiscard]] bool bares(const Junk::Core::Vec3& point) const;

    /// Gathers what of the sleeve reaches further than its end on the forearm, wider by as much as that is thicker
    /// there. The sleeve is all `points` for which `isSleeve` holds, which has one element for each.
    void push(std::span<Junk::Core::Vec3> points, const std::vector<bool>& isSleeve) const;

private:
    /// Where a point is along the forearm, in metres from the elbow, and how it lies off its middle.
    struct Place {
        float m_along = 0.0f;
        Junk::Core::Vec3 m_off{};
    };

    [[nodiscard]] Place placeOf(const Junk::Core::Vec3& point) const;
    [[nodiscard]] bool isOnArm(const Place& place) const;

    ClothLimb m_forearm;
    /// From the elbow to the wrist, and how far that is, in metres.
    Junk::Core::Vec3 m_way{};
    float m_length = 0.0f;
    float m_end = 0.0f;
};

}  // namespace MakersDozen::Creator
