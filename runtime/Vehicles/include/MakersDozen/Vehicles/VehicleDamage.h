#pragma once

#include <array>
#include <cstdint>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/DentField.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRig.h"

namespace MakersDozen::Vehicles {

/// Something hitting a vehicle, in the space of its `VehicleFrame`.
struct Blow {
    /// Where it hits.
    Junk::Core::Vec3 m_point{};
    /// How fast it comes at the vehicle there, in metres a second.
    Junk::Core::Vec3 m_velocity{};
    /// How wide what hits is, in metres: a lamp post is about 0.2 and a wall more than 1.
    float m_radius = 0.4f;
};

/// What the crashes of a vehicle have done to it: its dents, and how far its parts are from coming off.
class VehicleDamage final {
public:
    VehicleDamage(const VehicleFrame& frame, const VehicleRig& rig);

    /// Damages the vehicle by `blow`. A blow slower than walking leaves no mark. Bit `i` of the result is set for each
    /// `Part` `i` that this blow tears off, by itself or with the part that it hangs on.
    std::uint32_t hit(const Blow& blow);

    /// Counts `part` as torn off, so that no blow does that again.
    void tearOff(Part part) noexcept;

    /// Makes the vehicle as new.
    void repair();

    [[nodiscard]] const DentField& dents() const noexcept;
    /// How damaged `part` is, from 0 for not at all to 1 for torn off.
    [[nodiscard]] float damageOf(Part part) const noexcept;
    /// How far a damaged `part` stands open that can no longer be shut, from 0 to 1.
    [[nodiscard]] float gapeOf(Part part) const noexcept;

private:
    VehicleRig m_rig;
    DentField m_dents;
    std::array<Junk::Core::Vec3, PART_COUNT> m_middles{};
    std::array<float, PART_COUNT> m_damage{};
};

}  // namespace MakersDozen::Vehicles
