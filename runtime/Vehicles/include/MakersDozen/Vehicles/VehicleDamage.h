#pragma once

#include <array>
#include <cstdint>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/DentField.h"
#include "MakersDozen/Vehicles/ScrapeMap.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehiclePlace.h"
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

/// How a wheel stands that crashes have bent, in radians.
struct WheelBend {
    /// How much farther to the left it points.
    float m_toe = 0.0f;
    /// How far its top leans to the left.
    float m_camber = 0.0f;

    friend constexpr bool operator==(const WheelBend&, const WheelBend&) = default;
};

/// What the crashes of a vehicle have done to it: its dents and its scratches, how far its parts are from coming off,
/// and what they did to its engine and its wheels.
class VehicleDamage final {
public:
    VehicleDamage(const VehicleFrame& frame, const VehicleRig& rig);

    /// Damages the vehicle by `blow`. A blow at up to 12 km/h leaves no mark, nor does one from below at twice that,
    /// as when a vehicle lands on the road. Bit `i` of the result is set for each
    /// `Part` `i` that this blow tears off, by itself or with the part that it hangs on.
    std::uint32_t hit(const Blow& blow);

    /// Scratches the vehicle where `scrape` runs along it.
    void scrape(const Scrape& scrape);

    /// Wears the engine by `harm` more, from 0 for not at all to 1 for a sound one that is done for.
    void wearEngine(float harm) noexcept;

    /// Counts `part` as torn off, so that no blow does that again.
    void tearOff(Part part) noexcept;

    /// Makes the vehicle as new.
    void repair();

    [[nodiscard]] const DentField& dents() const noexcept;
    [[nodiscard]] ScrapeMap& scrapes() noexcept;
    [[nodiscard]] const ScrapeMap& scrapes() const noexcept;
    /// How damaged `part` is, from 0 for not at all to 1 for torn off.
    [[nodiscard]] float damageOf(Part part) const noexcept;
    /// How far a damaged `part` stands open that can no longer be shut, from 0 to 1.
    [[nodiscard]] float gapeOf(Part part) const noexcept;
    /// How far a damaged bumper hangs down, in radians: at its left end when it is positive, at its right one when it
    /// is negative.
    [[nodiscard]] float sagOf(Part part) const noexcept;
    /// How damaged the engine is, from 0 for not at all to 1 for done for.
    [[nodiscard]] float engineDamage() const noexcept;
    /// How bent the wheel `wheel`, a `wheelIndex`, is.
    [[nodiscard]] const WheelBend& bendOf(std::size_t wheel) const noexcept;

private:
    /// Bends the wheels that are near `blow`, which crushes the body by `depth` metres.
    void bendWheels(const Blow& blow, float depth);
    /// Leaves the marks of `blow` on the paint.
    void scuff(const Blow& blow, float depth);

    VehicleFrame m_frame;
    VehicleRig m_rig;
    DentField m_dents;
    ScrapeMap m_scrapes;
    float m_engineDamage = 0.0f;
    std::array<WheelBend, MOST_WHEELS> m_bends{};
    /// Which end of each part was hit the harder, from -1 for the right one to 1 for the left one.
    std::array<float, PART_COUNT> m_sides{};
    std::array<Junk::Core::Vec3, PART_COUNT> m_middles{};
    std::array<float, PART_COUNT> m_damage{};
};

}  // namespace MakersDozen::Vehicles
