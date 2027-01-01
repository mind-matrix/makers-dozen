#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Animation/InertialBlend.h"
#include "Junk/Animation/MotionMatcher.h"
#include "Junk/Animation/PathForecast.h"
#include "Junk/Animation/PathWarp.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Creator/SteeredMotion.h"
#include "MakersDozen/Roaming/Bearing.h"
#include "MakersDozen/Roaming/ObstacleAhead.h"
#include "MakersDozen/Roaming/PhysicsFloor.h"
#include "MakersDozen/Roaming/RoamingMotion.h"

namespace MakersDozen::Roaming {

class Clearance;
class GlidingBody;
struct FootMoment;

/// What a player wants of a character.
struct RoamWish {
    /// Where to, along x and z of the world. Its length, up to 1, says how much of its speed the character goes.
    Junk::Core::Vec3 m_way{};
    bool m_runs = false;
    bool m_crouches = false;
    /// The character jumps, or gets over what is in its way, each time this becomes true.
    bool m_jumps = false;
    /// Which way it faces, in radians to the left of +Z; where it goes to when not set.
    std::optional<float> m_facing{};
};

/// The measures of a character that goes about, in metres.
struct RoamerBody {
    float m_legLength = 0.85f;
    float m_height = 1.75f;
    Bearing m_bearing{};
    /// The layers with the bodies that the character jumps over, onto and climbs. It only walks around the others.
    Junk::Physics::LayerMask m_climbs = Junk::Physics::ALL_LAYERS;
    /// The collision layer that the character is on. Bodies on layers that do not collide with it when the character
    /// is put into the world are neither in its way nor its floor.
    std::uint8_t m_layer = 0;
};

/// What a character is doing.
enum class Doing : std::uint8_t {
    /// Standing, walking, running and landing.
    GOING,
    /// Getting over something, or jumping.
    ACTING,
    FALLING,
};

/// How somebody lies on the ground.
struct Lying {
    /// Where the joint of the pelvis is, and how it is turned, in the world.
    Junk::Core::Transform m_hips{};
    /// How each joint is turned against its parent. The first of them is the pelvis and does not count.
    std::span<const Junk::Core::Quat> m_joints{};
};

/// A character that a player steers through a physics world: it walks and runs by recorded motion that fits, steps up
/// and down, jumps over and onto what is in its way, and falls off edges.
class Roamer final : public Creator::SteeredMotionInterface {
public:
    /// Puts a character with the measures `body` at `start` into `world`, which has to outlive this. Returns `nullptr`,
    /// after logging the reason, when the measures are none of a person or the world is full.
    [[nodiscard]] static std::unique_ptr<Roamer> create(
        std::shared_ptr<const RoamingMotion> motion,
        Junk::Physics::PhysicsWorld& world,
        const RoamerBody& body,
        const Junk::Animation::Standing& start);
    ~Roamer() override;

    /// Goes on for `seconds`, between two steps of the world.
    void advance(float seconds, const RoamWish& wish);

    /// Has the character get up from the ground, on which it is as `lying` says, by the recording that begins most like
    /// that. From then on `sample` has the pose, and `standing` the place, of that recording. Returns `false` when
    /// there is no such recording.
    bool rise(const Lying& lying);
    /// Puts the character elsewhere, standing.
    void moveTo(const Junk::Animation::Standing& standing);

    [[nodiscard]] const Junk::Animation::Standing& standing() const noexcept;
    /// Where that is for a `Creator::Character`.
    [[nodiscard]] Creator::CharacterPlace place() const noexcept;
    /// Which way it is turning to, in radians to the left of +Z.
    [[nodiscard]] float wantedHeading() const noexcept;
    /// How the character moves, in metres a second.
    [[nodiscard]] const Junk::Core::Vec3& velocity() const noexcept;
    [[nodiscard]] Doing doing() const noexcept;
    /// The action performed, or null.
    [[nodiscard]] const Action* action() const noexcept;
    [[nodiscard]] const PhysicsFloor& floor() const noexcept;
    /// What leaves the character's own body out of a search in the world, such as that of a camera.
    [[nodiscard]] Junk::Physics::QueryFilter filter() const noexcept;
    [[nodiscard]] const Junk::Animation::MotionMatcher& matcher() const noexcept;

    void sample(std::span<Junk::Core::Transform> pose) const override;
    [[nodiscard]] std::uint32_t momentIn(float seconds) const override;
    void sampleMoment(std::uint32_t moment, std::span<Junk::Core::Transform> pose) const override;
    [[nodiscard]] float footing() const override;
    [[nodiscard]] std::array<Creator::SteeredHand, 2> hands() const override;

private:
    /// An action as it is about to be performed.
    struct Plan {
        const Action* m_action = nullptr;
        Junk::Animation::MotionFrame m_start{};
        /// How far the character is from where it leaves the ground, and how far from there it lands, in metres.
        float m_runUp = 0.0f;
        float m_flight = 0.0f;
        /// How high it lands, seen from where it leaves, and how much higher than recorded it jumps, in metres.
        float m_landing = 0.0f;
        float m_rise = 0.0f;
        /// Whether the character gets over an obstacle rather than onto it. How far the front of that is from the
        /// character, how high it is there and at the highest, and how deep it is, in metres.
        bool m_isOver = false;
        float m_front = 0.0f;
        float m_height = 0.0f;
        float m_highest = 0.0f;
        float m_depth = 0.0f;
        /// How little it fits.
        float m_cost = 0.0f;
    };

    /// How an action gets over something, in metres: how far the character is from where it leaves the ground for it,
    /// by how much it may be nearer or farther, how far from there it lands, and how much higher than recorded it
    /// jumps.
    struct Course {
        float m_runUp = 0.0f;
        float m_slack = 0.0f;
        float m_flight = 0.0f;
        float m_rise = 0.0f;
    };

    struct Approach {
        Junk::Core::Vec3 m_way{};
        bool m_runs = false;
    };

    struct Slope {
        float m_height = 0.0f;
        /// How many metres it rises for each metre ahead.
        float m_grade = 0.0f;
    };

    /// A hand on an obstacle from one frame to another, and where its wrist is in the world.
    struct Grasp {
        std::uint32_t m_first = 0;
        std::uint32_t m_last = 0;
        Junk::Core::Transform m_wrist{};
    };

    /// Where the ankles are in the pose while somebody stands, and how much that counts.
    struct HeldFeet {
        std::array<Junk::Core::Vec3, 2> m_ankles{};
        float m_share = 0.0f;
        bool m_isHeld = false;
    };

    Roamer(
        std::shared_ptr<const RoamingMotion> motion,
        Junk::Physics::PhysicsWorld& world,
        const RoamerBody& body,
        const Junk::Animation::Standing& start);

    void go(float seconds, const RoamWish& wish);
    /// What the motion has to be of that is searched for `wish`. Notes for how long the character stands.
    [[nodiscard]] MotionTag tagFor(const RoamWish& wish, float seconds);
    void act(float seconds);
    void fall(float seconds);

    /// How fast the character goes in the end when the player keeps to `wish`, in metres a second.
    [[nodiscard]] Junk::Core::Vec3 wantedSpeed(const RoamWish& wish) const;
    /// Notes that something in the way of the character has just taken `lost` from its speed, and slows it down when
    /// that lasts.
    void noteLoss(const Junk::Core::Vec3& lost, float seconds);
    /// How high the floor is that somebody at `place` stands on or falls to.
    [[nodiscard]] float floorUnder(const Junk::Core::Vec3& place) const;
    /// How high the floor is around `place` and how it rises along the way of the character: on stairs, a slope through
    /// the steps.
    [[nodiscard]] Slope slopeAlong(const Junk::Core::Vec3& place) const;
    /// Has the steps of the motion, which goes `recorded` metres a second as seen from the character, carry it `wanted`
    /// metres a second.
    void fitSteps(const Junk::Core::Vec3& recorded, const Junk::Core::Vec3& wanted, float seconds);
    /// Starts to jump, if what is ahead along `wanted` can be got over from here. Returns whether it does.
    bool startAction(const Junk::Core::Vec3& wanted, bool wantsAhead);
    /// The best way to get over or onto `obstacle`, which is ahead along `way`.
    [[nodiscard]] std::optional<Plan>
    planOver(const ObstacleAhead& obstacle, const Junk::Core::Vec3& way, bool isFast, bool wantsAhead) const;
    /// Adds to the best plan so far those for the actions of `kinds`.
    void considerAll(
        std::initializer_list<ActionKind> kinds,
        const Plan& wanted,
        const Junk::Core::Vec3& way,
        bool isFree,
        std::optional<Plan>& best) const;
    /// Adds to the best plan so far those for `action` from here along `way` with the feet leaving `runUp` metres
    /// ahead, or as far ahead as recorded where nothing is to be got over.
    void consider(
        const Action& action,
        const Plan& wanted,
        const Junk::Core::Vec3& way,
        bool isFree,
        std::optional<Plan>& best) const;
    /// How `action` gets the character over or onto the obstacle of `wanted`, or none when it cannot.
    [[nodiscard]] std::optional<Course> courseOf(const Action& action, const Plan& wanted) const;
    [[nodiscard]] Course jumpOver(const Action& action, const Plan& wanted) const;
    /// How much higher the obstacle of `wanted` is than the one that `action` was made at, in metres, or 0 for an
    /// action that was made without any.
    [[nodiscard]] float offHeight(const Action& action, const Plan& wanted) const;
    /// How far the character gets as fast as it goes in a jump like `action` that takes `lasts` seconds, in metres.
    [[nodiscard]] float naturalFlight(const Action& action, float lasts) const;
    /// Whether the character can go `runUp` and jump as far as `plan` says along `way` without running into anything.
    [[nodiscard]] bool hasRoom(const Plan& plan, const Junk::Core::Vec3& way, float runUp, bool isFree) const;
    void begin(const Plan& plan, const Junk::Core::Vec3& way);
    /// Takes hold of the obstacle where `plan` has the hands on it.
    void takeHold(const Plan& plan, const Junk::Core::Vec3& way);
    /// Works out how much higher than recorded the feet go to clear the obstacle of `plan`.
    void clearFeet(const Plan& plan, const Junk::Core::Vec3& way);
    /// What a foot that goes through `moments` does to step over the obstacle of `plan`, or up onto it.
    [[nodiscard]] std::vector<FootMoment> steppedUp(std::vector<FootMoment> moments, const Plan& plan) const;
    /// Where the foot on `side` is at each frame of the action from its start on.
    [[nodiscard]] std::vector<FootMoment> footAlong(std::size_t side, const Plan& plan, const Junk::Core::Vec3& way)
        const;
    /// How far ahead of where they are recorded the feet are under the character at `moment`, in metres, that steps
    /// over something from closer than recorded.
    [[nodiscard]] float shiftAt(float moment) const;
    /// How much higher and farther ahead than recorded the foot of `side` has to be now, in metres.
    [[nodiscard]] Junk::Core::Vec3 clearanceOf(std::size_t side) const;
    /// Lets the feet go over from where they are to where they have to be now that another action, or none, is done.
    void changeFeet();
    void moveFeet(float seconds);
    void makeRoom(float room, float seconds);
    /// How far over the way of its action the character is at `moment`, in metres, and how fast the action is played
    /// then.
    [[nodiscard]] float raisedAt(float moment) const;
    [[nodiscard]] float paceAt(float moment) const;
    /// The frame played and how much of the next one, counted in frames.
    [[nodiscard]] float moment() const noexcept;
    void startFalling();
    [[nodiscard]] std::uint32_t numberOf(const Junk::Animation::MotionFrame& frame) const noexcept;

    std::shared_ptr<const RoamingMotion> m_motion;
    RoamerBody m_body;
    /// The layers whose bodies the character meets.
    Junk::Physics::LayerMask m_layers = Junk::Physics::ALL_LAYERS;
    PhysicsFloor m_floor;
    /// Only what the character climbs.
    PhysicsFloor m_obstacles;
    std::unique_ptr<Clearance> m_clearance;
    std::unique_ptr<GlidingBody> m_glider;
    Junk::Animation::MotionMatcher m_matcher;

    Doing m_doing = Doing::GOING;
    Junk::Animation::Standing m_standing{};
    Junk::Core::Vec3 m_velocity{};
    /// How the player steers, in metres a second.
    Junk::Animation::Steering m_steering{};
    float m_footing = 1.0f;
    /// How fast it falls, in metres a second.
    float m_sinks = 0.0f;
    /// For how long it has been doing what it does, in seconds.
    float m_doesFor = 0.0f;

    /// How much of its speed things in its way take from the character, in metres a second.
    Junk::Core::Vec3 m_loss{};
    /// The floor around it.
    Slope m_slope{};
    /// How far a foot is moved for each metre that the motion has it to the left of the hip and ahead of it.
    Junk::Core::Vec3 m_stepsAside{};
    Junk::Core::Vec3 m_stepsAhead{};
    float m_pace = 1.0f;

    bool m_jumpIsHeld = false;
    /// How much longer a jump that was asked for is waited with until it fits.
    float m_jumpWaits = 0.0f;
    /// How the character goes up to something that it is about to get over, and how much longer it may.
    std::optional<Approach> m_approach{};
    float m_approachesFor = 0.0f;

    const Action* m_action = nullptr;
    std::optional<Junk::Animation::PathWarp> m_warp{};
    float m_rise = 0.0f;
    /// How high the place is that it steps up onto, in metres.
    float m_stepsUp = 0.0f;
    /// How high the floor is that the character climbs from.
    float m_climbsFrom = 0.0f;
    std::array<Grasp, 2> m_grasps{};
    /// How much higher and farther ahead than recorded each foot goes at each frame of the action from `m_firstClear`
    /// on, in metres.
    std::uint32_t m_firstClear = 0;
    std::array<std::vector<Junk::Core::Vec3>, 2> m_clearsAt{};
    /// How much higher and farther ahead than recorded each foot is now, in metres, and what that still lacks.
    std::array<Junk::Core::Vec3, 2> m_clears{};
    std::array<Junk::Animation::Settling, 2> m_clearsLag{};
    /// How far ahead of the character its ankles can go before the toes run into something, in metres.
    float m_room = 0.0f;
    /// For how many seconds the character has stood, and its feet, which stay where they were then.
    float m_standsFor = 0.0f;
    HeldFeet m_feet;
    /// How far the character still is from where it stands or from the way of its action.
    Junk::Animation::Settling m_off{};
};

}  // namespace MakersDozen::Roaming
