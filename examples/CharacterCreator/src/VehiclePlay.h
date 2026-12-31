#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>

#include "CreatorPortInterface.h"
#include "GroundPlan.h"
#include "Junk/Animation/PathWarp.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Platform/Event.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/Quality.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterModel.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Driving/DrivenVehicle.h"
#include "MakersDozen/Driving/DriverInput.h"
#include "MakersDozen/Riding/Mount.h"
#include "MakersDozen/Riding/Rider.h"
#include "MakersDozen/Riding/RiderFigure.h"
#include "MakersDozen/Roaming/Approach.h"
#include "MakersDozen/Roaming/Roamer.h"
#include "MakersDozen/Vehicles/Vehicle.h"
#include "MakersDozen/Vehicles/VehicleKit.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Water/Lake.h"
#include "MakersDozen/Water/WaterSurface.h"
#include "SceneCut.h"
#include "TestCamera.h"

namespace MakersDozen::CharacterCreator {

/// How the picture is, that a vehicle is drawn for.
struct PictureSize {
    /// In pixels, and how many times wider than high it is.
    float m_height = 720.0f;
    float m_aspect = 1.0f;
};

/// A vehicle on the test ground, and the character that walks up to it, gets in, drives it and gets out again. Reports
/// `vehicle <style> <kind> <word>`, where the word tells what the player can do; `drive <speed> <height> <throttle>`
/// while the character drives; and `way <degrees> <metres>` to where it can get in while it is somewhere else,
/// clockwise from where the player looks.
class VehiclePlay final {
public:
    /// The collision layer of the vehicle, which characters do not climb, and that of parts which came off.
    static constexpr std::uint8_t LAYER = 1;
    static constexpr std::uint8_t LOOSE_LAYER = 2;

    /// What the vehicle has to do with. All of it must outlive it.
    struct Surroundings {
        Junk::Render::ForwardRenderer& m_renderer;
        Junk::Render::SceneGraph& m_scene;
        Junk::Render::QualityTier m_tier;
        const Creator::BodySpace& m_space;
        Creator::Animator& m_animator;
        Creator::CharacterModel& m_model;
        CreatorPortInterface& m_port;
        Junk::Physics::PhysicsWorld& m_world;
        Driving::Course& m_course;
        TestCamera& m_camera;
        SceneCut& m_cut;
        Riding::RiderFigure& m_figure;
    };

    /// Returns `nullptr`, after logging the reason, when the device fails. `bring` has to be called next.
    [[nodiscard]] static std::unique_ptr<VehiclePlay> create(const Surroundings& surroundings);
    ~VehiclePlay();
    VehiclePlay(const VehiclePlay&) = delete;
    VehiclePlay& operator=(const VehiclePlay&) = delete;

    /// Has another vehicle than the last one stand there, or one that looks like `recipe`, and sets the course up for
    /// it. Nobody may ride. Returns `false`, after logging the reason, when the device fails or the world is full.
    bool bring(const std::optional<Vehicles::VehicleRecipe>& recipe = std::nullopt);
    /// What leaves the vehicle out of a search in the world, and the body of `roamer`.
    [[nodiscard]] static Junk::Physics::QueryFilter withoutVehicle(const Roaming::Roamer& roamer) noexcept;

    /// How the ground around the vehicle is laid out.
    [[nodiscard]] const GroundPlan& plan() const noexcept;

    /// Goes on with the body that the character has now, which `roamer` moves on foot.
    void setBody(Roaming::Roamer& roamer);

    /// What the character on foot does for the next `seconds`, given what the player wants. `uses` is whether the
    /// player asked to get in or out since the last call.
    [[nodiscard]] Roaming::RoamWish
    steer(const Roaming::RoamWish& wish, bool uses, Roaming::Roamer& roamer, float seconds);
    /// Has the player, who does `extra` with controls that `events` do not tell about, drive for the next frame, or get
    /// out if `uses` says so and the vehicle stands.
    void drive(
        std::span<const Junk::Platform::Event> events,
        const Driving::Controls& extra,
        bool uses,
        Roaming::Roamer& roamer);

    /// Around each step of the world, which takes `seconds`.
    void beforeStep(float seconds);
    void afterStep(float seconds);
    /// Shows the vehicle `share` of the way from the place before the last step to that after it, in a picture like
    /// `picture`, and moves the one who rides it on by `seconds`.
    void show(float seconds, float share, const PictureSize& picture, Roaming::Roamer& roamer);

    /// Whether the character can get in from where it stands.
    [[nodiscard]] bool isWithinReach() const noexcept;
    /// Whether the character gets in, drives or gets out, so that this moves it.
    [[nodiscard]] bool isRidden() const noexcept;
    /// Whether the character sits in the vehicle.
    [[nodiscard]] bool isDriven() const noexcept;
    /// Where the character is while the vehicle is ridden.
    [[nodiscard]] const Creator::CharacterPlace& rider() const noexcept;
    [[nodiscard]] const Vehicles::VehicleFrame& frame() const noexcept;
    /// Where the vehicle is as it is shown.
    [[nodiscard]] const Junk::Core::Vec3& middle() const noexcept;
    /// What there is to look at for someone who is about to get in, or who drives and minds where that leads.
    [[nodiscard]] std::optional<Junk::Core::Vec3> pointOfInterest() const;
    /// How high the water is at `point`, or nothing where there is none.
    [[nodiscard]] std::optional<float> waterAt(const Junk::Core::Vec3& point) const;

private:
    enum class State : std::uint8_t {
        /// The character is somewhere else.
        FAR,
        NEAR,
        /// The character walks to where it gets in.
        APPROACHED,
        BOARDED,
        DRIVEN,
        LEFT,
    };

    explicit VehiclePlay(const Surroundings& surroundings);

    [[nodiscard]] bool isAfloat() const noexcept;
    /// Whether nobody can see anyone get in, so that the character is there at once.
    [[nodiscard]] bool isEnteredAtOnce() const noexcept;
    /// Whether the character gets in where a camera on the pier cannot see it.
    [[nodiscard]] bool isLowDown() const noexcept;
    [[nodiscard]] bool isNear(const Roaming::Roamer& roamer) const;
    /// Whether the player may leave the vehicle now, be it for the pier that a boat has gone away from.
    [[nodiscard]] bool canGetOut() const;
    /// Whether the vehicle stands still enough to step out of.
    [[nodiscard]] bool isStill() const;
    /// Whether a boat lies where it was at the start.
    [[nodiscard]] bool isAtBerth() const;
    /// The vehicle upright, without its rolling and pitching.
    [[nodiscard]] Junk::Core::Transform level() const;
    /// Where the character stands beside the vehicle to get in, or nothing where there is no room.
    [[nodiscard]] std::optional<Junk::Animation::Standing> besideIt(const Roaming::Roamer& roamer) const;
    /// Where there is room for the character near the vehicle, if anywhere.
    [[nodiscard]] std::optional<Junk::Animation::Standing> somewhereNear(const Roaming::Roamer& roamer) const;
    /// The height of the floor at `place`, if there is room for `roamer` to stand, `reach` metres higher or lower.
    /// `away` points away from the vehicle, on whose side someone may stand close to an edge.
    [[nodiscard]] std::optional<float> floorAt(
        const Junk::Core::Vec3& place,
        const Junk::Core::Vec3& away,
        float reach,
        const Roaming::Roamer& roamer) const;

    /// Tells the figure what body the character has.
    void measure();
    void getIn(Roaming::Roamer& roamer);
    void getOut(Roaming::Roamer& roamer);
    void sit(Roaming::Roamer& roamer);
    /// Has the character stand at `standing` at once, on foot.
    void stand(const Junk::Animation::Standing& standing, Roaming::Roamer& roamer);
    /// Has the camera look over the shoulder of the character, who stands at `standing`, along the vehicle.
    void goBehind(const Junk::Animation::Standing& standing, const Roaming::Roamer& roamer, bool atOnce);
    /// Takes the vehicle back to where it was at the start.
    void takeBack();
    [[nodiscard]] bool drawWater(const Vehicles::VehiclePlace& place);
    void light();
    void report(const Roaming::Roamer& roamer, float seconds);
    void reportWay(const Roaming::Roamer& roamer);

    Surroundings m_surroundings;
    std::mt19937 m_random{std::random_device{}()};
    std::unique_ptr<Vehicles::VehicleKit> m_kit;
    std::unique_ptr<Vehicles::Vehicle> m_vehicle;
    Water::Lake m_lake;
    std::unique_ptr<Water::WaterSurface> m_water;
    std::unique_ptr<Driving::DrivenVehicle> m_car;
    std::unique_ptr<Driving::DriverInput> m_input;
    GroundPlan m_plan{};
    std::unique_ptr<Riding::Rider> m_rider;
    Riding::Mount m_mount{};
    State m_state = State::FAR;
    std::optional<Roaming::Approach> m_approach{};
    /// Whether a boat still lies at its berth.
    bool m_isMoored = false;
    Driving::Controls m_controls{};
    float m_sinceReport = 0.0f;
    std::string m_reported;
};

}  // namespace MakersDozen::CharacterCreator
