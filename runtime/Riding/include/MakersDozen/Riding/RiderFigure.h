#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/AttachPoints.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/HandGrasps.h"
#include "MakersDozen/Creator/LimbGuard.h"
#include "MakersDozen/Creator/Motion.h"

namespace MakersDozen::Riding {

/// The measures of someone who rides, in metres.
struct RiderMeasures {
    /// How high the hip joints are over the floor when the body stands, and over what it sits on.
    float m_hipsStanding = 0.9f;
    float m_hipsSitting = 0.09f;
    /// From the hip joint to the ankle, and from the shoulder to the wrist, both stretched.
    float m_leg = 0.82f;
    float m_arm = 0.52f;
    /// From the hip joint to the knee, and how far the front of the thigh is from the line between them, two
    /// thirds of the way down.
    float m_thigh = 0.41f;
    float m_thighFront = 0.08f;
    /// From the hip joints up to the shoulders and up to the top of the head.
    float m_trunk = 0.5f;
    float m_sitting = 0.88f;
};

/// How a body holds itself. All places and turns are in one space, against standing upright and looking along +Z.
struct RiderPose {
    /// The middle between the hip joints, and how the pelvis is turned.
    Junk::Core::Transform m_hips{};
    /// How far the back above it is bent forwards, turned to the left and leant to the left, in radians.
    Junk::Core::Vec3 m_back{};
    Junk::Core::Quat m_head{};
    /// The left palm and the right one, with the axes of `Creator::AttachPoint::LEFT_PALM`.
    std::array<Junk::Core::Transform, 2> m_palms{};
    /// How far the elbows point outwards, in radians away from straight back while the arm hangs and from straight down
    /// while it reaches ahead.
    std::array<float, 2> m_elbowsOut{};
    /// The places under the balls of the feet, and how the feet are turned.
    std::array<Junk::Core::Transform, 2> m_balls{};
    /// How far the knees point outwards, in radians away from ahead while the leg stands and from straight up while it
    /// is stretched ahead.
    std::array<float, 2> m_kneesOut{};
};

/// Finds how the joints of a body turn for a `RiderPose`.
class RiderFigure final {
public:
    /// For bodies of `space`, moved by the clips of `library` and with the hands that `holds.mdca` tells about. Both
    /// must outlive it. Returns `nullptr`, after logging the reason, when a joint or a grasp is missing.
    [[nodiscard]] static std::unique_ptr<RiderFigure>
    create(const Creator::BodySpace& space, const Creator::MotionLibrary& library, const Creator::ArrayFile& holds);

    /// Takes the measures of `body` in `clothes`, whose left fingers end at `ends`, which stands on soles at the height
    /// `ground` at rest, and for which `legLength` metres are the unit of length of clips.
    void setBody(
        const Creator::BodyShape& body,
        std::span<const Creator::WornCloth> clothes,
        std::span<const Creator::FingerEnd> ends,
        float ground,
        float legLength);

    [[nodiscard]] const RiderMeasures& measures() const noexcept;

    /// Where the wrist of `side`, 0 for the left one, is when its palm is at `palm`, and the ankle when the place under
    /// the ball of its foot is at `ball`.
    [[nodiscard]] Junk::Core::Transform wristOf(std::size_t side, const Junk::Core::Transform& palm) const;
    [[nodiscard]] Junk::Core::Vec3 ankleOf(std::size_t side, const Junk::Core::Transform& ball) const;
    /// Where the place under the ball of the foot is when the ankle is at `ankle`.
    [[nodiscard]] Junk::Core::Transform ballOf(std::size_t side, const Junk::Core::Transform& ankle) const;
    /// Where the place under the ball of the foot is of someone who stands at the origin and looks along +Z.
    [[nodiscard]] Junk::Core::Transform standingBall(std::size_t side) const;

    /// Where the shoulders are in `pose`, left then right.
    [[nodiscard]] std::array<Junk::Core::Vec3, 2> shoulders(const RiderPose& pose) const;
    /// Which way the forearm of `side` points in `pose`, from the elbow to the wrist.
    [[nodiscard]] Junk::Core::Vec3 forearm(const RiderPose& pose, std::size_t side) const;
    /// How the foot of `side` is turned while it hangs from its shin in `pose`.
    [[nodiscard]] Junk::Core::Quat hangingFoot(const RiderPose& pose, std::size_t side) const;

    /// The fingers of `side` around a bar `radius` thick that lies across its palm, or flat on something.
    [[nodiscard]] Creator::FingerTurns closedAround(std::size_t side, float radius) const;
    [[nodiscard]] Creator::FingerTurns laidFlat(std::size_t side) const;

    /// Writes `pose`, whose space is that of the character, into `nodes`, which has one transform for each node of the
    /// library's rig and is at rest.
    void write(const RiderPose& pose, std::span<Junk::Core::Transform> nodes) const;
    /// Writes into `nodes`, which is at rest, that the hands may touch the body.
    void free(std::span<Junk::Core::Transform> nodes) const;

private:
    /// Three joints: a hip, knee and ankle, or a shoulder, elbow and wrist.
    struct Limb {
        std::size_t m_from = 0;
        std::size_t m_hinge = 0;
        std::size_t m_end = 0;
    };

    RiderFigure(const Creator::BodySpace& space, const Creator::MotionLibrary& library);

    /// Turns the joints from the hips up to the shoulders and the head in `locals`, which is at rest, and returns where
    /// all joints are then.
    [[nodiscard]] std::vector<Junk::Core::Transform> bendTrunk(
        const RiderPose& pose,
        std::span<Junk::Core::Quat> locals) const;
    /// Where all joints are when each is turned against its parent by `locals` and the hips are at `hips`.
    [[nodiscard]] std::vector<Junk::Core::Transform> placed(
        const Junk::Core::Vec3& hips,
        std::span<const Junk::Core::Quat> locals) const;
    /// How the two bones of `limb` are turned against their rest when it goes along `way` and bends towards `towards`.
    [[nodiscard]] std::pair<Junk::Core::Quat, Junk::Core::Quat> limbTo(
        const Limb& limb,
        const Junk::Core::Vec3& way,
        const Junk::Core::Vec3& towards,
        const Junk::Core::Vec3& hingeAtRest) const;
    /// The same for the leg of `side`.
    [[nodiscard]] std::pair<Junk::Core::Quat, Junk::Core::Quat> legTo(const RiderPose& pose, std::size_t side) const;
    /// The same for the arm of `side` with its palm where `pose` has it and all joints up to the shoulder at `globals`.
    [[nodiscard]] std::pair<Junk::Core::Quat, Junk::Core::Quat>
    armTo(const RiderPose& pose, std::size_t side, std::span<const Junk::Core::Transform> globals) const;
    /// Writes what `limbTo` tells, for a limb that hangs on a joint turned by `parent` and has its end turned by `end`.
    static void place(
        const Limb& limb,
        const Junk::Core::Quat& parent,
        const std::pair<Junk::Core::Quat, Junk::Core::Quat>& bones,
        const Junk::Core::Quat& end,
        std::span<Junk::Core::Quat> locals);

    const Creator::BodySpace& m_space;
    const Creator::MotionLibrary& m_library;
    std::unique_ptr<Creator::AttachPoints> m_points;
    std::unique_ptr<Creator::HandGrasps> m_grasps;
    std::size_t m_handle = 0;
    std::size_t m_flat = 0;

    std::array<Limb, 2> m_legs{};
    std::array<Limb, 2> m_arms{};
    std::array<std::size_t, 2> m_clavicles{};
    std::array<std::size_t, 2> m_toes{};
    std::array<std::size_t, 4> m_back{};
    std::array<std::size_t, 4> m_neck{};

    std::vector<Junk::Core::Vec3> m_rest;
    std::vector<Creator::FingerEnd> m_ends;
    Junk::Core::Vec3 m_hips{};
    RiderMeasures m_measures{};
    float m_ground = 0.0f;
    float m_legLength = 1.0f;
};

}  // namespace MakersDozen::Riding
