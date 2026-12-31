#pragma once

#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "CreatorPortInterface.h"
#include "ItemStage.h"
#include "Junk/Core/Transform.h"
#include "Junk/Input/ActionMap.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Platform/Event.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Runtime/FixedStep.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterModel.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Roaming/FollowCamera.h"
#include "MakersDozen/Roaming/Roamer.h"
#include "MakersDozen/Roaming/RoamerInput.h"
#include "MakersDozen/Roaming/RoamingMotion.h"
#include "MakersDozen/Vehicles/Showroom.h"
#include "WeaponPlay.h"

namespace MakersDozen::CharacterCreator {

/// What stands on the test ground, around the origin, where the character starts and looks along +Z.
[[nodiscard]] std::vector<Driving::Obstacle> testObstacles();

/// Somewhere outdoors to try the character out: the player steers it over, onto and around obstacles, and picks up a
/// weapon to hit targets with (`WeaponPlay`).
class TestGround final {
public:
    /// What the test ground is put up in. All of it must outlive the test ground.
    struct Surroundings {
        Junk::Render::ForwardRenderer& m_renderer;
        Junk::Render::SceneGraph& m_scene;
        /// Has the body of the character to steer.
        Creator::Animator& m_animator;
        Creator::CharacterModel& m_model;
        /// Brings the weapon.
        ItemStage& m_items;
        CreatorPortInterface& m_port;
    };

    /// Puts the test ground up and the character, whose body is `body`, on it. Gives `m_renderer` its environment.
    /// Returns `nullptr`, after logging the reason, when the device fails or the world is full.
    [[nodiscard]] static std::unique_ptr<TestGround> create(
        const Surroundings& surroundings,
        std::shared_ptr<const Roaming::RoamingMotion> motion,
        const Creator::BodyShape& body);

    ~TestGround();
    TestGround(const TestGround&) = delete;
    TestGround& operator=(const TestGround&) = delete;

    /// Has the character be `body` from now on, where it is. Returns `false`, after logging the reason, when the world
    /// is full.
    bool setBody(const Creator::BodyShape& body);
    /// The width and height of the shadow map from now on, in texels.
    void setShadowTexels(std::uint32_t texels);

    /// What the player does with the controls on the page.
    void steer(float aside, float ahead) noexcept;
    /// Presses the control `name`, or lets it go: `"run"`, `"crouch"`, `"jump"`, `"use"` to pick the weapon up,
    /// `"stow"` to put it away, `"aim"` or `"strike"`.
    void press(std::string_view name, bool isDown) noexcept;
    /// Puts the character back where it started, and lays out another weapon.
    void restart();

    /// Takes in what the player did in the last `seconds` and moves the character and all that moves around it. Where
    /// the character is then has to be shown before the next call.
    void advance(std::span<const Junk::Platform::Event> events, float seconds);
    /// Does what the pose of the character, which `advance` led to, brings with it.
    void strike();

    [[nodiscard]] Roaming::FollowCamera& camera() noexcept;
    /// How far the camera is from the character, in metres.
    [[nodiscard]] float distance() const;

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

    Surroundings m_surroundings;
    std::shared_ptr<const Roaming::RoamingMotion> m_motion;
    Vehicles::ShowroomSettings m_settings{};
    std::unique_ptr<Vehicles::Showroom> m_place;
    std::unique_ptr<Junk::Physics::PhysicsWorld> m_world;
    std::unique_ptr<Driving::Course> m_course;
    std::unique_ptr<Roaming::Roamer> m_roamer;
    std::unique_ptr<WeaponPlay> m_weapon;
    std::unique_ptr<Roaming::RoamerInput> m_input;
    WeaponActions m_actions{};
    std::optional<Junk::Runtime::FixedStepAccumulator> m_steps;
    Roaming::FollowCamera m_camera;
    float m_height = 1.75f;
    Roaming::RoamControls m_controls{};
    WeaponWish m_wish{};
    /// Whether a jump or a stroke was asked for since the last `advance`, however short.
    bool m_hasTapped = false;
    bool m_hasStruck = false;
};

}  // namespace MakersDozen::CharacterCreator
