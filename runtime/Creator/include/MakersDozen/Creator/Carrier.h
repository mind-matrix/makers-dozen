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

#include "Junk/Animation/Animator.h"
#include "Junk/Core/Transform.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/AttachPoints.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/HandGrasps.h"
#include "MakersDozen/Creator/ItemHolds.h"
#include "MakersDozen/Creator/WornCloth.h"

namespace MakersDozen::Creator {

/// Where an item is that a character holds, wears or reaches for.
struct ItemPlace {
    enum class Kind : std::uint8_t {
        /// In the world, at `m_place`.
        WORLD,
        /// Worn at `m_point`.
        POINT,
        LEFT_HAND,
        RIGHT_HAND,
        /// Between both hands, such as a crate.
        BOTH_HANDS,
    };

    Kind m_kind = Kind::WORLD;
    AttachPoint m_point = AttachPoint::BACK;
    Junk::Core::Transform m_place{};

    [[nodiscard]] static ItemPlace standing(const Junk::Core::Transform& place) noexcept;
    [[nodiscard]] static ItemPlace wornAt(AttachPoint point) noexcept;
    [[nodiscard]] static ItemPlace heldIn(Hand hand) noexcept;
    [[nodiscard]] static ItemPlace heldInBothHands() noexcept;
};

/// Moves items between the places and hands of a character, and its hands with them.
///
/// Items lie at the attachment points of any body, over its clothes. A hand that holds or reaches for an item is
/// brought to its grip, whatever the clips do with it, and its fingers close until they touch it. Wherever an item goes
/// next, it starts out from where it is, and what hands hold stays outside of the body.
class Carrier final {
public:
    using ItemId = std::uint32_t;

    /// The seconds an item takes to its new place, and a hand to an item, when nothing else is said.
    static constexpr float SETTLES = 0.25f;

    /// Reads where bodies of `space` carry things from `holds.mdca`. Returns `nullptr`, after logging the reason, when
    /// it is incomplete.
    [[nodiscard]] static std::unique_ptr<Carrier> create(const ArrayFile& holds, const BodySpace& space);

    /// Lays all items on `body` in `clothes`. `ends` are the ends of the left fingers of the body, as `Animator` has
    /// them.
    void setBody(const BodyShape& body, std::span<const WornCloth> clothes, std::span<const FingerEnd> ends);

    /// Lets the character have to do with an item that is held as `item` says and is at `place`. The events of clips
    /// call it `name`, or mean it when they name none and it was added first.
    ItemId add(std::shared_ptr<const ItemHolds> item, const ItemPlace& place, std::string_view name = {});
    void remove(ItemId id);
    /// Lets the item be held as `item` says from now on; it stays where it is, and the hands stay on it.
    void refit(ItemId id, std::shared_ptr<const ItemHolds> item);
    /// Keeps the item, which is at `places` in its own space, out of the body and its clothes while hands hold it that
    /// the clips do not let touch the body.
    void setOutline(ItemId id, std::span<const Junk::Core::Vec3> places);

    /// Brings the item to `place` within `seconds`. The hands that hold it there take hold of it, others let go.
    void move(ItemId id, const ItemPlace& place, float seconds = SETTLES);

    /// Brings `hand` to its grip on the item within `seconds` and keeps it there. Returns `false` when the item has
    /// none for that hand.
    bool reach(Hand hand, ItemId id, float seconds = SETTLES);
    /// Lets `hand` go back to what the clips do with it.
    void release(Hand hand, float seconds = SETTLES);

    /// The place in the world that events call `spot`, such as where something is to be set down.
    void setSpot(const Junk::Core::Transform& spot) noexcept;

    /// Does what an event of a clip tells, once the items followed the pose it happens in; returns whether it is one of
    /// these. The payload may end with the seconds it
    /// takes and the name of an item, in any order.
    /// - `reach right`: the hand goes to its grip on the item; also `left` and `both`.
    /// - `take right`: the item is held in that hand from now on, or between `both`. A hand that holds it already
    /// stays.
    /// - `put left-hip`: the item goes to that attachment point, or to the `spot`. Hands stay on it.
    /// - `release right`: the hand lets go.
    bool act(std::string_view event, std::string_view payload);

    /// What the hands have to do `seconds` later, for a character that stands at `standing` in the world.
    [[nodiscard]] std::span<const HandTask> advance(float seconds, const Junk::Core::Transform& standing);

    /// Lets the items follow the pose that `animator` is in now.
    void follow(const Animator& animator);

    /// Where the item is, in the character's space.
    [[nodiscard]] Junk::Core::Transform at(ItemId id) const;
    /// Where the place `mark` of the item is, such as the muzzle of a rifle, or without one the item itself, in the
    /// world. Empty when the item or the mark is not there.
    [[nodiscard]] std::optional<Junk::Core::Transform> inWorld(ItemId id, std::string_view mark = {}) const;
    /// What the place `mark` of the item goes along with where the item belongs, which is what an `Aim` takes. Empty
    /// when the item or the mark is not there.
    [[nodiscard]] std::optional<FollowingPlace> belongs(ItemId id, std::string_view mark = {}) const;
    [[nodiscard]] ItemPlace placeOf(ItemId id) const;
    /// Whether `hand` holds an item or reaches for one.
    [[nodiscard]] bool isBusy(Hand hand) const noexcept;

    [[nodiscard]] const AttachPoints& points() const noexcept;
    [[nodiscard]] const HandGrasps& grasps() const noexcept;
    /// Where the palms are relative to the wrists, left then right.
    [[nodiscard]] std::array<Junk::Core::Transform, 2> palms() const noexcept;

private:
    struct Carried {
        ItemId m_id = 0;
        std::string m_name{};
        std::shared_ptr<const ItemHolds> m_holds{};
        ItemPlace m_place{};
        /// Where the item was when it began to go to its place. It goes on along with what it went along with there.
        FollowingPlace m_from{};
        float m_passed = 0.0f;
        float m_seconds = 0.0f;
        /// In the character's space.
        Junk::Core::Transform m_at{};
        /// How far it has moved to stay out of the body, in the character's space.
        Junk::Core::Vec3 m_aside{};
        /// How far it moves aside in the time that it takes to give way.
        Junk::Core::Vec3 m_asideSpeed{};
        /// What takes up room, few enough places to try all of them for every pose.
        std::vector<Junk::Core::Vec3> m_outline{};
        /// The fingers of each hand around it.
        std::array<FingerTurns, 2> m_fingers{};
    };

    /// A hand on an item, or on its way there or back.
    struct Hold {
        Hand m_hand = Hand::RIGHT;
        ItemId m_id = 0;
        float m_share = 0.0f;
        /// How fast the share grows; negative when the hand lets go.
        float m_rate = 0.0f;
        /// Where the wrist was, in the character's space, when the item was taken from the hand.
        std::optional<Junk::Core::Transform> m_left{};
    };

    Carrier() = default;

    [[nodiscard]] Carried* find(ItemId id) noexcept;
    [[nodiscard]] const Carried* find(ItemId id) const noexcept;
    [[nodiscard]] Carried* called(std::string_view name) noexcept;
    void closeFingers(Carried& carried) const;
    void bring(Carried& carried, const ItemPlace& place, float seconds);
    void letGo(Hold& hold, float seconds) const;
    /// Whether `hand` holds an item that is at `place`.
    [[nodiscard]] static bool holds(const ItemPlace& place, Hand hand) noexcept;
    [[nodiscard]] HandTask taskOf(const Hold& hold) const;
    /// Where the item belongs.
    [[nodiscard]] FollowingPlace goalOf(const Carried& carried) const;
    /// How much of the way there it has gone, from 0 to 1.
    [[nodiscard]] static float gone(const Carried& carried) noexcept;
    /// Where what `place` goes along with is, in the character's space.
    [[nodiscard]] Junk::Core::Transform frameOf(const FollowingPlace& place) const;
    /// Where the item is as the clips move it, unless the body is in its way.
    [[nodiscard]] Junk::Core::Transform inClips(const Carried& carried) const;
    /// Lets the item give way to the body of `animator`.
    void clear(Carried& carried, const Animator& animator) const;

    std::unique_ptr<AttachPoints> m_points;
    std::unique_ptr<HandGrasps> m_grasps;
    std::vector<Carried> m_items;
    std::vector<Hold> m_holds;
    std::vector<HandTask> m_tasks;
    ItemId m_nextId = 1;
    /// The joints of the body at rest.
    std::vector<Junk::Core::Vec3> m_rest;
    std::vector<FingerEnd> m_ends;
    Junk::Core::Transform m_spot{};
    Junk::Core::Transform m_standing{};
    std::vector<Junk::Core::Transform> m_globals;
    std::array<Junk::Core::Transform, 2> m_wristsInClips{};
    Junk::Core::Transform m_betweenHands{};
    /// How many seconds the last `advance` took.
    float m_step = 0.0f;
};

}  // namespace MakersDozen::Creator
