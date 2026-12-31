#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Platform/Event.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Runtime/FixedStep.h"
#include "MakersDozen/Driving/BoatsInWater.h"
#include "MakersDozen/Driving/ChaseCamera.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Driving/DrivenVehicle.h"
#include "MakersDozen/Driving/DriverInput.h"
#include "MakersDozen/Driving/TrackPlace.h"
#include "MakersDozen/Vehicles/Vehicle.h"
#include "MakersDozen/Vehicles/VehicleKit.h"
#include "MakersDozen/Water/Lake.h"

namespace MakersDozen::VehicleCreator {

/// What a vehicle hits in a crash test.
enum class CrashKind {
    WALL,
    POST,
    /// The side of another vehicle, or of another boat.
    CAR,
};

/// The kind named `"wall"`, `"post"` or `"car"`, or `std::nullopt`.
[[nodiscard]] std::optional<CrashKind> crashKind(std::string_view name) noexcept;

/// Where the vehicle in the making is driven, flown and crashed: a road, an airfield or a lake.
class TestTrack final {
public:
    /// Has `vehicle` stand at the start of a course, what floats on `lake`, which the track moves on with it. All of
    /// these must outlive the track. Returns `nullptr`, after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<TestTrack> create(
        Junk::Render::ForwardRenderer& renderer,
        Junk::Render::SceneGraph& scene,
        Vehicles::VehicleKit& kit,
        Vehicles::Vehicle& vehicle,
        Water::Lake& lake);

    TestTrack(const TestTrack&) = delete;
    TestTrack& operator=(const TestTrack&) = delete;

    /// Puts the course up again and the vehicle, as new, at its start.
    bool restart();
    /// Has the vehicle, as new, roll at `speed` metres a second into something of `kind`, seen from its side.
    bool crash(CrashKind kind, float speed);
    /// Goes on where the vehicle is after its looks changed, or from the start after it became one for another place.
    bool renew();

    /// Has the camera stand far enough away for a picture whose clear part is `width` picture heights wide.
    void setClearWidth(float width) noexcept;

    /// How fast time passes, from 0 for not at all to 1.
    void setPace(float pace) noexcept;
    /// How much damage the vehicles take from now on, as `Driving::DrivingSettings::m_damage`.
    void setDamage(float damage) noexcept;

    /// Takes in what the player did in the last `seconds` and moves everything on. Bit `i` of the result is set for
    /// each `Vehicles::Part` `i` that came off the vehicle.
    Vehicles::PartSet advance(std::span<const Junk::Platform::Event> events, float seconds);

    /// Shows everything, seen from `camera` in a picture `height` pixels high.
    void draw(float height);
    /// Adds the boats that `draw` shows to `boats`.
    void gather(Driving::BoatsInWater& boats) const;

    [[nodiscard]] Driving::DriverInput& input() noexcept;
    [[nodiscard]] Driving::ChaseCamera& camera() noexcept;
    [[nodiscard]] const Driving::DrivenVehicle& car() const noexcept;
    [[nodiscard]] Driving::Controls controls() const;
    /// Where the vehicle is seen.
    [[nodiscard]] Junk::Core::Vec3 middle() const;

private:
    TestTrack(
        Vehicles::VehicleKit& kit,
        Vehicles::Vehicle& vehicle,
        Water::Lake& lake,
        std::unique_ptr<Junk::Physics::PhysicsWorld> world,
        const Junk::Runtime::FixedStepAccumulator& steps);

    /// Has the vehicle stand at `place` with `obstacles` around it.
    [[nodiscard]] bool start(std::span<const Driving::Obstacle> obstacles, const Junk::Core::Transform& place);
    /// Has what flies come back over the other edge of the country, which is the same there.
    void turnBack();
    /// Has `vehicle` stand at `place`.
    [[nodiscard]] std::unique_ptr<Driving::DrivenVehicle> drivenAt(
        Vehicles::Vehicle& vehicle,
        const Junk::Core::Transform& place);

    Vehicles::Vehicle& m_vehicle;
    Vehicles::VehicleKit& m_kit;
    Water::Lake& m_lake;
    Driving::TrackPlace m_place = Driving::TrackPlace::ROAD;
    std::unique_ptr<Junk::Physics::PhysicsWorld> m_world;
    std::unique_ptr<Driving::Course> m_course;
    std::unique_ptr<Driving::DrivenVehicle> m_car;
    /// What `CrashKind::CAR` crashes into.
    std::unique_ptr<Vehicles::Vehicle> m_other;
    std::unique_ptr<Driving::DrivenVehicle> m_otherCar;
    std::unique_ptr<Driving::DriverInput> m_input;
    Driving::ChaseCamera m_camera;
    Junk::Runtime::FixedStepAccumulator m_steps;
    float m_pace = 1.0f;
    float m_damage = 1.0f;
    float m_width = 1.0f;
    /// How far the picture is from the state before the last step to that after it, and how long after the last one.
    float m_share = 1.0f;
    float m_seconds = 0.0f;
};

}  // namespace MakersDozen::VehicleCreator
