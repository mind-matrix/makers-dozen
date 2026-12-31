#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "CreatorPortInterface.h"
#include "GroundPlan.h"
#include "ItemStage.h"
#include "Junk/Core/Transform.h"
#include "Junk/Input/ActionMap.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Platform/Event.h"
#include "Junk/Render/Camera.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/Quality.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Runtime/FixedStep.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterModel.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Riding/RiderFigure.h"
#include "MakersDozen/Roaming/Roamer.h"
#include "MakersDozen/Roaming/RoamerInput.h"
#include "MakersDozen/Roaming/RoamingMotion.h"
#include "MakersDozen/Vehicles/Showroom.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "SceneCut.h"
#include "SeatPlay.h"
#include "TestCamera.h"
#include "VehiclePlay.h"
#include "WeaponPlay.h"

namespace MakersDozen::CharacterCreator {

/// Somewhere outdoors to try the character out: the player steers it over, onto and around obstacles, picks up a weapon
/// to hit targets with (`WeaponPlay`), and drives a vehicle (`VehiclePlay`).
class TestGround final {
public:
    /// What the test ground is put up in. All of it must outlive the test ground.
    struct Surroundings {
        Junk::Render::ForwardRenderer& m_renderer;
        Junk::Render::SceneGraph& m_scene;
        Junk::Render::QualityTier m_tier;
        const Creator::BodySpace& m_space;
        /// Has the body of the character to steer.
        Creator::Animator& m_animator;
        Creator::CharacterModel& m_model;
        /// Brings the weapon.
        ItemStage& m_items;
        CreatorPortInterface& m_port;
        Riding::RiderFigure& m_figure;
    };

    /// Puts the test ground up with any vehicle, or one that looks like `vehicle`, and the character, whose body is
    /// `body` and who goes with `bearing`, on it. Gives `m_renderer` its environment.
    /// Returns `nullptr`, after logging the reason, when the device fails or the world is full.
    [[nodiscard]] static std::unique_ptr<TestGround> create(
        const Surroundings& surroundings,
        std::shared_ptr<const Roaming::RoamingMotion> motion,
        const Creator::BodyShape& body,
        const Roaming::Bearing& bearing,
        const std::optional<Vehicles::VehicleRecipe>& vehicle = std::nullopt);

    ~TestGround();
    TestGround(const TestGround&) = delete;
    TestGround& operator=(const TestGround&) = delete;

    /// Has the character be `body`, and go with `bearing`, from now on, where it is. Returns `false`, after logging the
    /// reason, when the world is full.
    bool setBody(const Creator::BodyShape& body, const Roaming::Bearing& bearing);
    /// The width and height of the shadow map from now on, in texels.
    void setShadowTexels(std::uint32_t texels);
    /// The size of the picture from now on.
    void setPicture(const PictureSize& picture) noexcept;

    /// What the player does with the controls on the page. In a vehicle that steers. An aeroplane climbs with it too,
    /// and a helicopter flies ahead and back.
    void steer(float aside, float ahead) noexcept;
    /// Presses the control `name`, or lets it go. On foot these are `"run"`, `"crouch"`, `"jump"`, `"use"` to pick the
    /// weapon up or get in, `"stow"` to put it away, `"aim"` and `"strike"`; in a vehicle `"faster"`, `"slower"`,
    /// which have a helicopter climb and sink, `"brake"` and `"use"` to get out.
    void press(std::string_view name, bool isDown) noexcept;
    /// Puts the character back where it started, with another weapon and another vehicle, or one that looks like
    /// `vehicle`. Returns `false`, after logging the reason, when the device fails or the world is full.
    bool restart(const std::optional<Vehicles::VehicleRecipe>& vehicle = std::nullopt);

    /// Takes in what the player did in the last `seconds` and moves the character and all that moves around it. Where
    /// the character is then has to be shown before the next call.
    void advance(std::span<const Junk::Platform::Event> events, float seconds);
    /// Does what the pose of the character, which `advance` led to, brings with it.
    void strike();

    void orbit(float yaw, float pitch) noexcept;
    void zoom(float factor) noexcept;
    /// What the character looks at, in its own space.
    [[nodiscard]] Junk::Core::Vec3 pointOfInterest() const;
    /// Where the camera is.
    [[nodiscard]] Junk::Core::Transform view() const;
    [[nodiscard]] Junk::Render::Camera lens() const;
    /// How far the camera is from the character, in metres.
    [[nodiscard]] float distance() const;
    [[nodiscard]] const GroundPlan& plan() const noexcept;

private:
    /// What the player does with the controls for the weapon, besides those for the character.
    struct WeaponActions {
        Junk::Input::ActionId m_use{};
        Junk::Input::ActionId m_stow{};
        Junk::Input::ActionId m_aim{};
        Junk::Input::ActionId m_strike{};
        /// Strikes while the player aims.
        Junk::Input::ActionId m_strikeAiming{};
    };

    TestGround(const Surroundings& surroundings, std::shared_ptr<const Roaming::RoamingMotion> motion);

    [[nodiscard]] bool bindWeapon();
    /// What the player wants of the weapon now.
    [[nodiscard]] WeaponWish weaponWish();
    /// Lays the ground out for the vehicle that is there, with the character at its start.
    [[nodiscard]] bool layOut();
    void showShadows();
    void moveOnFoot(const WeaponWish& weapon, float seconds);
    /// Whether something else than the player's steering moves the character: a vehicle or a seat.
    [[nodiscard]] bool isCarried() const noexcept;
    /// Where the character is, as it is shown.
    [[nodiscard]] Creator::CharacterPlace place() const;

    Surroundings m_surroundings;
    std::shared_ptr<const Roaming::RoamingMotion> m_motion;
    Vehicles::ShowroomSettings m_settings{};
    std::unique_ptr<Vehicles::Showroom> m_place;
    std::unique_ptr<Junk::Physics::PhysicsWorld> m_world;
    std::unique_ptr<Driving::Course> m_course;
    std::unique_ptr<Roaming::Roamer> m_roamer;
    SceneCut m_cut;
    TestCamera m_camera;
    std::unique_ptr<VehiclePlay> m_vehicle;
    std::unique_ptr<WeaponPlay> m_weapon;
    std::unique_ptr<SeatPlay> m_seat;
    std::unique_ptr<Roaming::RoamerInput> m_input;
    WeaponActions m_actions{};
    std::optional<Junk::Runtime::FixedStepAccumulator> m_steps;
    PictureSize m_picture{};
    float m_height = 1.75f;
    Roaming::RoamControls m_controls{};
    /// What the player does with the pedals on the page.
    bool m_goesFaster = false;
    bool m_goesSlower = false;
    bool m_brakes = false;
    WeaponWish m_wish{};
    /// Whether a jump or a stroke was asked for since the last `advance`, however short.
    bool m_hasTapped = false;
    bool m_hasStruck = false;
};

}  // namespace MakersDozen::CharacterCreator
