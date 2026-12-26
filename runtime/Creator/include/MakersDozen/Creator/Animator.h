#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "Junk/Animation/Animator.h"
#include "Junk/Animation/Pose.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArmYield.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/LimbGuard.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Creator/Soles.h"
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

/// Brings a body to life: plays clips and fades between them, one over another in layers, plants the feet for the
/// body's own legs, and adds breath, blinks, a wandering gaze that comes back to whoever watches, and an expression.
/// The arms are kept out of the body and its clothes, however wide it is.
class Animator final {
public:
    /// Prepares to move bodies of `space` with the clips of `library`; both must outlive the animator. Returns
    /// `nullptr`, after logging the reason, when the rig lacks a joint the animator needs.
    [[nodiscard]] static std::unique_ptr<Animator> create(const BodySpace& space, const MotionLibrary& library);

    /// Moves `body` from now on, standing on `soles` and keeping its arms and fingers out of it and its `clothes`,
    /// given from the skin outwards.
    void setBody(const BodyShape& body, const Soles& soles, std::span<const WornCloth> clothes);

    /// Fades to `clip` on the base layer. A clip that does not loop goes back to the one before it when it ends.
    void play(std::size_t clip, bool loops);

    /// What plays the clips of the library. Its layers let a part of the body play a clip of its own, and its events
    /// tell what happened in the last `advance`, which alone moves its time on. What plays on the base layer without
    /// `play` goes on until something else is played.
    [[nodiscard]] Junk::Animation::Animator& player() noexcept;

    void setExpression(const Expression& expression) noexcept;

    /// Where the character looks when it looks at someone, in its own space.
    void setViewer(const Junk::Core::Vec3& viewer) noexcept;

    /// Holds the clip, breath and blinks where they are, or lets them go on.
    void setPaused(bool paused) noexcept;

    /// Works out the next pose, `seconds` later.
    void advance(float seconds);

    [[nodiscard]] std::size_t clip() const noexcept;
    /// Each joint relative to its parent.
    [[nodiscard]] std::span<const Junk::Core::Transform> locals() const noexcept;
    /// Each joint in the character's space.
    [[nodiscard]] std::span<const Junk::Core::Transform> globals() const noexcept;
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

    struct Named {
        std::array<Reach, 2> m_legs{};
        std::array<Reach, 2> m_arms{};
        std::array<std::size_t, 2> m_toes{};
        std::array<std::size_t, 2> m_knuckle{};
        /// The three joints of each finger, from the thumb on.
        std::array<std::array<std::array<std::size_t, 3>, LimbGuard::FINGERS>, 2> m_fingers{};
        std::array<std::size_t, 2> m_clavicle{};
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
    };

    Animator(const BodySpace& space, const MotionLibrary& library);
    /// Goes on in the clips, and works out `m_pose` and `m_shownYields` there.
    void advanceClips(float seconds);
    /// Takes `m_pose`, with `breath` of the breath, from 0 to 1.
    void strike(float breath);
    void advanceBlink(float seconds);
    void advanceGaze(float seconds);
    void breathe(float share);
    /// How high the hip is over the ankle at rest.
    [[nodiscard]] float legLength(std::size_t side) const;
    /// How far under the ankle of `side` the lowest place of its sole is, as the foot is turned; negative.
    [[nodiscard]] float lowestUnder(std::size_t side) const;
    /// Lowers the hips until a leg whose foot stands at its goal can reach it.
    void lowerHips(const std::array<Junk::Core::Vec3, 2>& goals);
    void plantFeet();
    void joinPalms();
    /// The arms in the pose taken.
    [[nodiscard]] SwungBody swung() const;
    /// How many moments of `clip` the arms are kept out of the body at, and how many seconds these are apart.
    [[nodiscard]] std::size_t momentsOf(std::size_t clip) const;
    [[nodiscard]] float apart(std::size_t clip, bool loops) const;
    /// How far the arms give way `seconds` into `clip`. Worked out for the whole clip the first time it is played on a
    /// body, in which case `m_pose` and the pose taken are lost.
    [[nodiscard]] ArmYields yieldsOfClip(const Junk::Animation::ActiveClip& clip);
    /// How far the arms give way in all that is played.
    [[nodiscard]] ArmYields yieldsNow();
    /// Moves the arms and fingers aside, by `m_shownYields`.
    void clearArms();
    /// Brings the end of `limb` to `goal`, or as near as it gets, without turning the end.
    void reach(const Reach& limb, const Junk::Core::Vec3& goal);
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
    /// Whether the body has just taken the place of another. Its arms move like the other's for a frame, as putting on
    /// a body takes long enough without them.
    bool m_isNewBody = false;

    std::unique_ptr<Junk::Animation::Animator> m_player;
    /// The clips' pose, of `MotionLibrary::rig`.
    Junk::Animation::Pose m_pose;
    std::vector<float> m_efforts;
    /// What the base layer goes back to when the clip that `play` performs once ends.
    std::size_t m_restingClip = 0;
    std::optional<std::size_t> m_performed;

    Expression m_expression{};
    Expression m_shown{};
    bool m_paused = false;
    float m_clock = 0.0f;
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
