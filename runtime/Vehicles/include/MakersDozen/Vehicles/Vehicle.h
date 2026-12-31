#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "Junk/Core/Aabb.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleDamage.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehiclePlace.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Vehicles/VehicleRig.h"
#include "MakersDozen/Vehicles/VehicleShape.h"

namespace MakersDozen::Vehicles {

/// Which lamps of a vehicle are on.
struct VehicleLights {
    /// How brightly the head lamps shine, from 0 to 1; about 0.4 is dipped. The tail lamps are on with them, and on an
    /// aircraft the red and green ones at the ends of its wings.
    float m_head = 0.0f;
    bool m_brake = false;
    bool m_reverse = false;
    /// The indicators, which blink by themselves. Both are the hazard lights.
    bool m_left = false;
    bool m_right = false;
    /// The lamps of `Roof::LIGHT_BAR`.
    bool m_work = false;
    /// The lamps of `Roof::BEACONS` and the red and white ones of an aircraft, which flash by themselves.
    bool m_beacons = false;
    /// Whether the head lamps light what is ahead of them. Renderers light with few lamps at once, so this is for the
    /// vehicle the player sees by.
    bool m_castsBeam = false;

    friend constexpr bool operator==(const VehicleLights&, const VehicleLights&) = default;
};

class VehicleKit;
class VehicleStore;

/// A vehicle in a game: its look, its moving parts, its lamps and its damage.
class Vehicle final {
public:
    /// The most entities of the scene that a vehicle takes.
    static constexpr std::size_t MOST_ENTITIES = 5 + PART_COUNT + 3 * MOST_WHEELS;

    ~Vehicle();
    Vehicle(const Vehicle&) = delete;
    Vehicle& operator=(const Vehicle&) = delete;

    /// Shows `recipe` from now on, undamaged when its shape changes. Vehicles that differ only in their colours share
    /// their shape, and showing a shape that is in use is quick. Returns `false`, after logging the reason and keeping
    /// the earlier look, when the device fails.
    bool show(const VehicleRecipe& recipe);

    /// Moves `part` towards standing open by `share` of the way, from 0 for shut to 1.
    void open(Part part, float share);
    void setLights(const VehicleLights& lights);

    /// Dents the vehicle. Bit `i` of the result is set for each `Part` `i` that this tears off: it hangs in its place
    /// until `takeOff`.
    PartSet hit(const Blow& blow);
    /// Scratches the vehicle where `scrape` runs along it. When more than 16 vehicles of a kit are scratched, the
    /// scratches of the others do not show.
    void scrape(const Scrape& scrape);
    /// As `VehicleDamage::wearEngine`.
    void wearEngine(float harm);
    /// Has `part` lie where `placeOff` puts it from now on, with what still hangs on it.
    void takeOff(Part part);
    /// Puts a part that is off its vehicle where `place` takes the space of the `VehicleFrame`, in the world.
    void placeOff(Part part, const Junk::Core::Transform& place);
    [[nodiscard]] bool isOff(Part part) const noexcept;
    /// Makes the vehicle as new, with all its parts on it.
    void repair();

    /// Moves the vehicle on by `seconds` to `place`, where the camera is at `viewer`, in the world. `pixelsPerMetre` is
    /// how many pixels of the picture one metre covers one metre away, which chooses the level of detail.
    void update(float seconds, const VehiclePlace& place, const Junk::Core::Vec3& viewer, float pixelsPerMetre);

    [[nodiscard]] const VehicleRecipe& recipe() const noexcept;
    [[nodiscard]] const VehicleFrame& frame() const noexcept;
    [[nodiscard]] const VehicleRig& rig() const noexcept;
    [[nodiscard]] const VehicleDamage& damage() const noexcept;
    /// What `part` fills on the undamaged vehicle, in the space of the `VehicleFrame`; the empty box when it is not
    /// there.
    [[nodiscard]] const Junk::Core::Aabb& boundsOf(Part part) const noexcept;
    /// Where the last `update` moved `part` to from where it is on a vehicle at rest, in the space of the
    /// `VehicleFrame`: what lies at a place on the resting part is where this takes it.
    [[nodiscard]] const Junk::Core::Transform& placeOf(Part part) const noexcept;
    /// How many triangles the vehicle has at each level of detail, with what is under its bonnet if the last `update`
    /// had that seen.
    [[nodiscard]] std::array<std::size_t, LEVEL_COUNT> triangles() const noexcept;
    /// The level of detail that the last `update` chose.
    [[nodiscard]] std::size_t level() const noexcept;
    /// The `LodSettings::m_maxScreenError` that has the vehicle drawn at `level` where the last `update` put it, with
    /// all its parts shut. A viewer inside the vehicle sees the finest level whatever the settings are.
    [[nodiscard]] float screenErrorFor(std::size_t level) const noexcept;

private:
    friend class VehicleKit;
    struct State;

    explicit Vehicle(std::unique_ptr<State> state);

    /// A vehicle in `store` that shows nothing yet; `nullptr`, after logging the reason, when there is no room for it.
    [[nodiscard]] static std::unique_ptr<Vehicle> create(VehicleStore& store);

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Vehicles
