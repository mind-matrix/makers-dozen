#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Junk/Animation/Animator.h"
#include "Junk/Animation/ContactLock.h"
#include "Junk/Animation/InertialBlend.h"
#include "Junk/Animation/Pose.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArmYield.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Creator/HandGrasps.h"
#include "MakersDozen/Creator/ItemHolds.h"
#include "MakersDozen/Creator/LimbGuard.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Creator/Soles.h"
#include "MakersDozen/Creator/SteeredMotion.h"
#include "MakersDozen/Creator/WornCloth.h"

namespace MakersDozen::Creator {

/// What a character's face shows, each from 0 to 1.
struct Expression {
    float m_smile = 0.12f;
    float m_browRaise = 0.0f;
    float m_browFurrow = 0.0f;
    float m_squint = 0.0f;
    float m_jawOpen = 0.0f;

    friend bool operator==(const Expression&, const Expression&) = default;
};

/// A place that goes along with something.
struct FollowingPlace {
    enum class Base : std::uint8_t {
        /// The character's space.
        CHARACTER,
        /// The joint `m_joint`.
        JOINT,
        /// The wrist of the left hand as the clips move it.
        LEFT_HAND,
        RIGHT_HAND,
        /// `Animator::betweenHands`.
        BOTH_HANDS,
    };

    Base m_base = Base::CHARACTER;
    std::size_t m_joint = 0;
    /// Relative to the base.
    Junk::Core::Transform m_place{};
};

/// What a hand does besides what the clips do with it: it goes to a place, and its fingers go to a pose.
struct HandTask {
    Hand m_hand = Hand::RIGHT;
    /// How much of the way from where the clips have it the hand goes, from 0 to 1.
    float m_reach = 0.0f;
    /// Where what the hand holds comes from and where it goes, and how much of the way it has gone, from 0 to 1.
    FollowingPlace m_from{};
    FollowingPlace m_to{};
    float m_gone = 1.0f;
    /// Where the wrist is, relative to what the hand holds.
    Junk::Core::Transform m_wrist{};
    /// How far from there it goes in the end, in the character's space.
    Junk::Core::Vec3 m_aside{};
    /// How much of the way from how the clips hold them to `m_fingers` the fingers go, from 0 to 1.
    float m_grasp = 0.0f;
    FingerTurns m_fingers{};
};

/// What the upper body turns to, so that something it holds points at a place.
struct Aim {
    /// Points along +Z, such as the muzzle in a hand.
    FollowingPlace m_from{};
    /// In the character's space.
    Junk::Core::Vec3 m_at{};
    /// How much of the way there the body turns, from 0 to 1.
    float m_share = 0.0f;
};

/// Where a character touches what is around it, left then right, in its own space: +Y points away from what is touched
/// and +Z to the toes or the fingers.
struct Contacts {
    /// Under the balls of the feet that stand.
    std::array<std::optional<Junk::Core::Transform>, 2> m_feet{};
    /// On the palms that hold on to something or lean on the floor.
    std::array<std::optional<Junk::Core::Transform>, 2> m_hands{};
};

/// The space between two palms: its origin in the middle, +X towards the left one and +Y up, though across +X.
[[nodiscard]] Junk::Core::Transform betweenPalms(const Junk::Core::Vec3& left, const Junk::Core::Vec3& right);

/// Brings a body to life: plays clips and fades between them, one over another in layers, plants the feet for the
/// body's own legs, and adds breath, blinks, a wandering gaze that comes back to whoever watches, and an
/// expression. The arms are kept out of the body and its clothes, however wide it is, and hands go where their
/// tasks tell, with their elbows beside the body.
class Animator final {
public:
    /// Prepares to move bodies of `space` with the clips of `library`; both must outlive the animator. Returns
    /// `nullptr`, after logging the reason, when the rig lacks a joint the animator needs.
    [[nodiscard]] static std::unique_ptr<Animator> create(const BodySpace& space, const MotionLibrary& library);

    /// Moves `body` from now on, standing on `soles` and keeping its arms and fingers out of it and its `clothes`,
    /// given from the skin outwards.
    void setBody(const BodyShape& body, const Soles& soles, std::span<const WornCloth> clothes);

    /// Keeps the arms and fingers out of what hangs at the body as well, until the next body is set.
    void makeRoomFor(const WornCloth& hanging);

    /// Fades to `clip` on the base layer. A clip that does not loop goes back to the one before it when it ends.
    void play(std::size_t clip, bool loops);

    /// Fades to `clip` over what the base layer plays, of which only what the clip does not move is still seen. A
    /// clip that does not loop fades to `next` when it ends, which loops, or leaves the body to the base layer
    /// without one.
    void playOver(std::size_t clip, bool loops, std::optional<std::size_t> next = std::nullopt);

    /// Leaves the body to the base layer.
    void stopOver();

    /// The clip `playOver` plays.
    [[nodiscard]] std::optional<std::size_t> clipOver() const noexcept;

    /// Has `motion`, which has to outlive this, move the body in place of the base layer until `stopSteering`, on
    /// `floor`. The feet stay where they stand in the world while the character moves on, however the motion is
    /// blended or bent, and each of them stands on the floor under it. `setPlace` has to tell where the character is.
    void steer(const SteeredMotionInterface& motion, const FloorInterface& floor);

    /// Goes on with the base layer.
    void stopSteering();

    /// Where the character is in the world from the next `advance` on.
    void setPlace(const CharacterPlace& place) noexcept;
    [[nodiscard]] const CharacterPlace& place() const noexcept;

    /// Tells the hands what to do from the next `advance` on, one task after another. `palms` are where the palms
    /// are relative to the wrists, left then right.
    void setHands(std::span<const HandTask> tasks, const std::array<Junk::Core::Transform, 2>& palms);

    /// Has the upper body turn from the next `advance` on until `aim.m_from` points at its goal, as far as a back bends
    /// for that. Feet and hips go on with what they do.
    void setAim(const Aim& aim) noexcept;

    /// Where the wrists are as the clips move them, left then right, before the tasks of the hands.
    [[nodiscard]] const std::array<Junk::Core::Transform, 2>& wristsInClips() const noexcept;

    /// The space between the palms as the clips move them.
    [[nodiscard]] const Junk::Core::Transform& betweenHands() const noexcept;

    /// How much the clips let the hand of `side`, 0 for the left one, touch the body, from 0 to 1.
    [[nodiscard]] float handFreedom(std::size_t side) const;

    /// How far something that is at `places`, in the character's space, has to move to be outside of the body and
    /// its clothes as they are posed.
    [[nodiscard]] Junk::Core::Vec3 wayOut(std::span<const Junk::Core::Vec3> places) const;

    /// The ends of the left fingers of the body.
    [[nodiscard]] std::span<const FingerEnd> fingerEnds() const noexcept;

    /// What plays the clips of the library. Its layers let a part of the body play a clip of its own, and its
    /// events tell what happened in the last `advance`, which alone moves its time on. What plays on the base layer
    /// without `play` goes on until something else is played.
    [[nodiscard]] Junk::Animation::Animator& player() noexcept;

    void setExpression(const Expression& expression) noexcept;

    /// Where the character looks when it looks at someone, in its own space.
    void setViewer(const Junk::Core::Vec3& viewer) noexcept;

    /// Holds the clip, breath and blinks where they are, or lets them go on.
    void setPaused(bool paused) noexcept;
    [[nodiscard]] bool isPaused() const noexcept;

    /// Whether the head and the eyes turn to the viewer and look around, or go along with the clips only. The
    /// events `look ahead` and `look around` of clips change it too.
    void setLooksAround(bool looks) noexcept;

    /// How high the hips are over the ankles at rest, in metres, which is the unit of length of clips.
    [[nodiscard]] float legLength() const;

    /// How long the legs are, as a share of those of the body that clips are made on: what stands in reach of that
    /// one at a place stands in reach of this one at its multiple.
    [[nodiscard]] float legScale() const;

    /// Works out the next pose, `seconds` later.
    void advance(float seconds);

    [[nodiscard]] std::size_t clip() const noexcept;
    /// Each joint relative to its parent.
    [[nodiscard]] std::span<const Junk::Core::Transform> locals() const noexcept;
    /// Each joint in the character's space.
    [[nodiscard]] std::span<const Junk::Core::Transform> globals() const noexcept;
    /// What the hands and feet of a steered character touch; nothing while the base layer moves it.
    [[nodiscard]] Contacts contacts() const;
    /// How far both lids of an eye are closed, from 0 to 1.
    [[nodiscard]] float lidsClosed() const noexcept;
    /// How far the gaze is turned up, in radians.
    [[nodiscard]] float gazePitch() const noexcept;
    /// How far the mouth is open, from 0 to 1.
    [[nodiscard]] float mouthOpen() const noexcept;
    /// How fast the character would travel forwards if it did not stay on the spot, in metres a second.
    [[nodiscard]] float speed() const noexcept;
    /// How hard each muscle of `body.mdca` works, from 0 to 1.
    [[nodiscard]] std::span<const float> efforts() const noexcept;

private:
    /// Three joints that reach for something: a hip, knee and ankle, or a shoulder, elbow and wrist.
    struct Reach {
        std::size_t m_from = 0;
        std::size_t m_hinge = 0;
        std::size_t m_end = 0;
        /// What `m_hinge` bends about, at rest.
        Junk::Core::Vec3 m_axis{};
    };

    /// How an arm reached last: its turns at the shoulder, the elbow, the forearm and the wrist.
    struct ReachedArm {
        std::array<Junk::Core::Quat, 4> m_turns{};
        float m_share = 0.0f;
        bool m_isLeaving = false;
        /// How far the elbow has swivelled, once it reaches.
        std::optional<float> m_swivel{};
    };

    struct Named {
        std::array<Reach, 2> m_legs{};
        std::array<Reach, 2> m_arms{};
        std::array<std::size_t, 2> m_toes{};
        std::array<std::size_t, 2> m_knuckle{};
        /// The three joints of each finger, from the thumb on.
        std::array<std::array<std::array<std::size_t, 3>, LimbGuard::FINGERS>, 2> m_fingers{};
        std::array<std::size_t, 2> m_clavicle{};
        std::array<std::size_t, 2> m_forearm{};
        std::array<std::size_t, 2> m_eye{};
        std::array<std::size_t, 2> m_lidUpper{};
        std::array<std::size_t, 2> m_lidLower{};
        std::array<std::size_t, 2> m_mouthCorner{};
        std::array<std::size_t, 2> m_cheek{};
        std::array<std::size_t, 2> m_browInner{};
        std::array<std::size_t, 2> m_browOuter{};
        std::size_t m_jaw = 0;
        std::size_t m_head = 0;
        std::size_t m_neck = 0;
        std::size_t m_chest = 0;
        std::size_t m_waist = 0;
        /// All joints of the back, from the hips up to the chest.
        std::vector<std::size_t> m_back{};
    };

    /// A foot in the world.
    struct Footing {
        Junk::Animation::ContactLock m_lock{};
        /// How far the foot is raised while in the air, and what that still lacks.
        float m_raise = 0.0f;
        Junk::Animation::Settling m_raised{};
        /// Where the ball of the foot was, and the floor that it goes by, once there is one.
        Junk::Core::Vec3 m_toes{};
        std::optional<FloorSpot> m_floor{};
        /// How far the foot goes ahead of the motion onto a step that its toes would run into, and what that still
        /// lacks.
        Junk::Core::Vec3 m_onto{};
        Junk::Animation::Settling m_ontoLag{};
        /// How far the height that counts for the floor under it still is from the real one.
        Junk::Animation::Settling m_floorLag{};
    };

    Animator(const BodySpace& space, const MotionLibrary& library);
    /// Goes on in the clips, and works out `m_pose` and `m_shownYields` there.
    void advanceClips(float seconds);
    /// Takes `m_pose`, with `breath` of the breath, from 0 to 1, in the world or, unless `isInWorld`, on level ground.
    void strike(float breath, bool isInWorld);
    void advanceBlink(float seconds);
    void advanceGaze(float seconds);
    void breathe(float share);
    /// How high the hip of `side` is over the ankle at rest.
    [[nodiscard]] float legLength(std::size_t side) const;
    /// How far under the ankle of `side` the lowest place of its sole is, as the foot is turned; negative.
    [[nodiscard]] float lowestUnder(std::size_t side) const;
    /// Lowers the hips until a leg whose foot stands at its goal can reach it, for each as much as its share.
    void lowerHips(const std::array<Junk::Core::Vec3, 2>& goals, const std::array<float, 2>& shares);
    /// `inWorld` as the character has it in its own space.
    [[nodiscard]] Junk::Core::Transform seenFromPlace(const Junk::Core::Transform& inWorld) const;
    /// Turns the foot of `side` as it stands on what `foot` tells, and returns where its ankle goes instead of `goal`.
    [[nodiscard]] Junk::Core::Vec3 standOn(std::size_t side, const SteeredFoot& foot, const Junk::Core::Vec3& goal);
    void plantFeet(bool isInWorld);
    /// The floor under `spot` for the foot of `side`, `lift` over the floor of the character, or that floor where it
    /// cannot step.
    [[nodiscard]] FloorSpot floorFor(std::size_t side, const Junk::Core::Vec3& spot, float lift) const;
    /// How far the edge of a step is ahead along `way` that a foot would run into whose ball is at `toes`; 0 when there
    /// is none.
    [[nodiscard]] float
    distanceToEdge(std::size_t side, const Junk::Core::Vec3& toes, const Junk::Core::Vec3& way, float lift) const;
    /// Where the ankle of `side`, which the motion has at `goal` with the sole `lift` over the floor, goes on the floor
    /// of the world. Leans the foot as that does.
    [[nodiscard]] Junk::Core::Vec3 footingOf(std::size_t side, const Junk::Core::Vec3& goal, float lift);
    void joinPalms();
    /// The arms in the pose taken.
    [[nodiscard]] SwungBody swung() const;
    /// How many moments of `clip` the arms are kept out of the body at, and how many seconds these are apart.
    [[nodiscard]] std::size_t momentsOf(std::size_t clip) const;
    [[nodiscard]] float apart(std::size_t clip, bool loops) const;
    /// How far the arms give way `seconds` into `clip`. Worked out for the whole clip the first time it is played
    /// on a body, in which case `m_pose` and the pose taken are lost.
    [[nodiscard]] ArmYields yieldsOfClip(const Junk::Animation::ActiveClip& clip);
    /// How far the arms give way in the steered motion, `seconds` after they last did.
    [[nodiscard]] ArmYields yieldsSteered(float seconds);
    /// How far they would in one of its moments alone.
    [[nodiscard]] const ArmYields& yieldsOfMoment(std::uint32_t moment);
    /// How far the arms give way in all that is played.
    [[nodiscard]] ArmYields yieldsNow(float seconds);
    /// Moves the arms and fingers aside, by `m_shownYields`.
    void clearArms();
    /// Brings the end of `limb` to `goal`, or as near as it gets, without turning the end.
    void reach(const Reach& limb, const Junk::Core::Vec3& goal);
    /// Brings the hands to where their tasks tell.
    void useHands();
    /// Lays hands of a steered character that would reach into the floor flat on it, bent at the wrist as far as that
    /// goes.
    void restHandsOnFloor();
    /// Turns the back to `m_aim`.
    void aimBody();
    /// Turns the back by `turn` in the character's space, each of its joints a part of it.
    void turnBack(const Junk::Core::Quat& turn);
    /// Moves the hips towards what the hands cannot reach otherwise, with the feet where they are.
    void leanTowardsGoals();
    /// Puts together what the hands do for the application and what a steered motion has them hold on to.
    void gatherReaching();
    /// Where `place` is, in the character's space.
    [[nodiscard]] Junk::Core::Transform placeOf(const FollowingPlace& place) const;
    /// Where `task` wants the wrist, in the character's space, when nothing is in the way.
    [[nodiscard]] Junk::Core::Transform goalOf(const HandTask& task) const;
    void noteHands();
    /// Plays on with the clips the library has now.
    [[nodiscard]] bool takeClips();
    void heedEvents();
    /// Bends the arm of `side` a `share` of the way from how it is to how it reaches `goal` with its wrist. While
    /// the share falls the arm leaves from how it reached last, wherever its goal goes.
    void bringHand(std::size_t side, const Junk::Core::Transform& goal, float share);
    /// Brings the wrist of `side` to `goal` with an arm that bends only as arms do. Where the wrist cannot turn as
    /// `goal` tells, it goes where the palm still lies as if it did.
    void reachWith(std::size_t side, const Junk::Core::Transform& goal);
    /// The angle by which the elbow of `side` has to swivel about the line from the shoulder to the wrist to leave
    /// the body.
    [[nodiscard]] float swivelOut(std::size_t side) const;
    /// Swivels the elbow of `side` by the angle it has come to, which follows `swivelOut` without haste.
    void swivel(std::size_t side);
    /// Turns the forearm along with the hand, as its two bones do.
    void twistForearm(std::size_t side);
    void lookAround();
    /// Turns the joints that reaching, blending and looking around took too far back within their limits.
    void holdJoints();
    /// Lets the flesh follow the pose taken.
    void carryFlesh();
    void showFace();
    void place(std::size_t from);

    const BodySpace& m_space;
    const MotionLibrary& m_library;
    Named m_named{};
    std::vector<Junk::Core::Vec3> m_rest;
    float m_height = 0.0f;
    Soles m_soles{};
    float m_ground = 0.0f;
    std::array<EyeShape, 2> m_eyes{};
    std::vector<Junk::Core::Transform> m_locals;
    std::vector<Junk::Core::Transform> m_globals;
    std::unique_ptr<LimbGuard> m_guard;
    /// How far the arms give way in each clip that has been played on the body, held at its end and then looping.
    std::vector<std::vector<ArmYields>> m_yields;
    ArmYields m_shownYields{};
    /// How far they do in the moments of the steered motion that have been played on the body, and in that motion now.
    std::unordered_map<std::uint32_t, ArmYields> m_momentYields;
    ArmYields m_steeredYields{};
    /// What was shown when the arms had to make room for something else, and how much of the way from there is
    /// gone.
    ArmYields m_yieldsBefore{};
    float m_roomMade = 1.0f;
    /// Whether the body has just taken the place of another. Its arms move like the other's for a frame, as putting
    /// on a body takes long enough without them.
    bool m_isNewBody = false;
    bool m_hasBody = false;

    std::unique_ptr<Junk::Animation::Animator> m_player;
    /// The clips' pose, of `MotionLibrary::rig`.
    Junk::Animation::Pose m_pose;
    std::vector<float> m_efforts;
    /// What the base layer goes back to when the clip that `play` performs once ends.
    std::size_t m_restingClip = 0;
    std::optional<std::size_t> m_performed;
    Junk::Animation::LayerId m_over{};
    /// What the layer over the base goes on with when `m_performedOver` ends.
    std::optional<std::size_t> m_nextOver;
    std::optional<std::size_t> m_performedOver;
    /// How much of the layer over the base is seen, and where that goes.
    float m_overShown = 0.0f;
    bool m_isOver = false;

    const SteeredMotionInterface* m_steered = nullptr;
    const FloorInterface* m_floor = nullptr;
    CharacterPlace m_place{};
    std::array<Footing, 2> m_footings{};

    Aim m_aim{};
    std::vector<HandTask> m_tasks;
    std::vector<HandTask> m_reaching;
    std::array<Junk::Core::Transform, 2> m_palms{};
    std::array<ReachedArm, 2> m_reached{};
    /// The axis about which each hand bends back at rest, and how far it does on a floor.
    std::array<Junk::Core::Vec3, 2> m_bendsBack{};
    std::array<float, 2> m_restedHands{};
    std::array<Junk::Core::Transform, 2> m_wristsInClips{};
    Junk::Core::Transform m_betweenHands{};
    std::array<Junk::Core::Vec3, 2> m_footGoals{};

    Expression m_expression{};
    Expression m_shown{};
    bool m_paused = false;
    bool m_looksAround = true;
    float m_clock = 0.0f;
    /// How many seconds the last `advance` took.
    float m_step = 0.0f;
    /// How much lower the hips are than in the motion so that both feet reach the floor, and what that still lacks.
    float m_hipsDrop = 0.0f;
    Junk::Animation::Settling m_hipsLag{};
    std::uint32_t m_draws = 0;
    float m_nextBlink = 1.6f;
    float m_blinkTime = 10.0f;
    float m_lids = 0.0f;
    Junk::Core::Vec3 m_viewer{0.0f, 1.6f, 3.0f};
    bool m_looksAtViewer = true;
    float m_nextGlance = 2.0f;
    float m_nextDart = 0.5f;
    std::array<float, 2> m_glance{};
    std::array<float, 2> m_dart{};
    std::array<float, 2> m_headTurn{};
    std::array<float, 2> m_eyeTurn{};
};

}  // namespace MakersDozen::Creator
