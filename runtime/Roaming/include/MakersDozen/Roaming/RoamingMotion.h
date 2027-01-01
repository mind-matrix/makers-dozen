#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Animation/MotionDatabase.h"
#include "Junk/Animation/PathWarp.h"
#include "Junk/Animation/Pose.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Roaming/Bearing.h"

namespace MakersDozen::Roaming {

/// What the motion of a stretch that is searched is, one bit each. Actions have none of them.
enum class MotionTag : std::uint32_t {
    /// Standing, walking and running upright.
    GO = 1U << 0U,
    CROUCH = 1U << 1U,
    /// Standing upright for as long as the player likes. That is what each stretch of `GO` is besides that loops and
    /// stays where it is.
    STAND = 1U << 2U,
};

/// What an action is for.
enum class ActionKind : std::uint8_t {
    /// A jump while running, after which the character runs on.
    LEAP,
    /// The like, after which it stands.
    LEAP_AND_STOP,
    /// A jump on the spot.
    HOP,
    /// A jump forwards from standing or walking.
    HOP_AHEAD,
    /// Over something low while walking, one foot after the other, or up onto it.
    STEP_OVER,
    ROLL,
    SLIDE,
    /// Over a wall at a run with a hand on it.
    VAULT,
    /// Onto an edge with both hands and then the feet.
    CLIMB,
    /// Getting up from lying face down, and from lying on the back. The character faces the way it does in the end all
    /// the time.
    RISE_FROM_FRONT,
    RISE_FROM_BACK,
    COUNT,
};

/// A hand on an obstacle for part of an action.
struct ActionHold {
    /// The first and the last frame in which it is there; both are 0 for a hand that is free.
    std::uint32_t m_first = 0;
    std::uint32_t m_last = 0;
    /// Where the palm is on top of the obstacle: how far to the left, and how far behind its front.
    float m_across = 0.0f;
    float m_beyond = 0.0f;
    /// Where the wrist is seen from there.
    Junk::Core::Transform m_wrist{};
};

/// Something recorded from its start to its end. Its numbers are frames of the database, its lengths in units of leg
/// lengths.
struct Action {
    ActionKind m_kind = ActionKind::HOP;
    std::uint32_t m_first = 0;
    /// The first frame in which neither foot stands, and the first after it in which one does. For somebody who steps
    /// over something, those in which the first foot leaves the ground and is down again.
    std::uint32_t m_leaves = 0;
    std::uint32_t m_lands = 0;
    /// The frame from which on the feet carry the character again.
    std::uint32_t m_stands = 0;
    /// The frame after which other motion may follow.
    std::uint32_t m_last = 0;
    /// How high over the ground both soles are at the highest, or how high an obstacle they are sure to clear.
    float m_soles = 0.0f;
    /// How far the front of that obstacle is from where the character leaves the ground, or 0 for a jump that was
    /// recorded without one.
    float m_front = 0.0f;
    /// How deep an obstacle there may be that the feet leave room for.
    float m_room = 0.0f;
    /// How high the obstacle is that the action was made at, or 0 for one that was made without any.
    float m_height = 0.0f;
    /// Of the left hand and the right one.
    std::array<ActionHold, 2> m_holds{};
    /// Where the character is at each frame from `m_first` to `m_last`, seen from where it is at `m_first`.
    std::vector<Junk::Animation::Standing> m_way{};

    /// Where it is at `frame`.
    [[nodiscard]] const Junk::Animation::Standing& at(std::uint32_t frame) const;
    /// The frame in which the character is behind an obstacle, or on it.
    [[nodiscard]] std::uint32_t arrives() const noexcept;
    /// How far it gets between leaving the ground and arriving there.
    [[nodiscard]] float flight() const;
};

/// Recorded motion of a character that goes about freely, as `training/creator_export/export_roaming.py` writes it.
class RoamingMotion final {
public:
    /// Reads `file` for the bodies of `space`. The fingers, which it has nothing of, are held as in the clips `walk`
    /// and `run` of `library`. Returns `nullptr`, after logging the reason, when it is incomplete.
    [[nodiscard]] static std::unique_ptr<RoamingMotion>
    create(const Creator::ArrayFile& file, const Creator::BodySpace& space, const Creator::MotionLibrary& library);

    [[nodiscard]] const std::shared_ptr<const Junk::Animation::MotionDatabase>& database() const noexcept;
    [[nodiscard]] std::span<const Action> actions() const noexcept;
    /// What developers find the recording by that `frame` is of: its name at its source, and before that what for, if
    /// it is of an action.
    [[nodiscard]] std::string_view nameOf(std::uint32_t frame) const noexcept;
    /// The frame that stands stillest, to begin with.
    [[nodiscard]] std::uint32_t standingFrame() const noexcept;

    /// Whether there is any motion of somebody who stands for longer.
    [[nodiscard]] bool canStand() const noexcept;

    /// The nodes of a pose that say where the left ankle and the right one are.
    [[nodiscard]] const std::array<std::uint32_t, 2>& ankles() const noexcept;

    /// Holds the fingers in `pose` as someone does who goes at `speed` leg lengths a second.
    void holdFingers(float speed, std::span<Junk::Core::Transform> pose) const;
    /// What gives the recorded people the bearing of someone else.
    [[nodiscard]] const Carriage& carriage() const noexcept;

private:
    explicit RoamingMotion(Carriage carriage);

    std::shared_ptr<const Junk::Animation::MotionDatabase> m_database;
    /// Of each stretch of the database.
    std::vector<std::string> m_names;
    std::vector<Action> m_actions;
    std::uint32_t m_standing = 0;
    Carriage m_carriage;
    std::array<std::uint32_t, 2> m_ankles{};
    std::vector<std::uint32_t> m_fingers;
    Junk::Animation::Pose m_relaxed;
    Junk::Animation::Pose m_clenched;
};

}  // namespace MakersDozen::Roaming
