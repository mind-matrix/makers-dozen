#pragma once

#include <array>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "CreatorPortInterface.h"
#include "ItemStage.h"
#include "Junk/Animation/PathForecast.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/CharacterModel.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Roaming/Approach.h"
#include "MakersDozen/Roaming/FollowCamera.h"
#include "MakersDozen/Roaming/Roamer.h"
#include "WeaponHandling.h"

namespace MakersDozen::CharacterCreator {

/// A weapon that lies on a table of a course: the character walks up to it, picks it up, aims and hits with it.
///
/// It reports `weapon <name> <state>` when the state changes, which is `far` or `near` while the weapon lies there,
/// then `held`, `raised` or `stowed`; and `struck <points>` for a hit on a target.
class WeaponPlay final {
public:
    /// What the weapon has to do with. All of it must outlive it.
    struct Surroundings {
        CreatorPortInterface& m_port;
        ItemStage& m_items;
        Creator::Animator& m_animator;
        Creator::CharacterModel& m_model;
        Junk::Physics::PhysicsWorld& m_world;
        Driving::Course& m_course;
    };

    /// `layOut` has to be called next.
    explicit WeaponPlay(const Surroundings& surroundings);
    ~WeaponPlay();
    WeaponPlay(const WeaponPlay&) = delete;
    WeaponPlay& operator=(const WeaponPlay&) = delete;

    /// Lays another weapon than the last one on `table`, an `ObstacleKind::TABLE`; `targets` are the ones to shoot at.
    void layOut(const Driving::Obstacle& table, std::vector<Driving::Obstacle> targets);

    /// Has the character wear what it holds, because it needs its hands, or hold it again.
    void putAside(bool isAside);

    /// What the character does for the next `seconds`, given what the player wants of it and of the weapon.
    [[nodiscard]] Roaming::RoamWish steer(
        const Roaming::RoamWish& wish,
        const WeaponWish& weapon,
        const Roaming::Roamer& roamer,
        const Roaming::FollowCamera& camera,
        float seconds);

    /// Has the character aim at what is in the middle of the picture of `camera`.
    void aim(const Roaming::Roamer& roamer, const Roaming::FollowCamera& camera, float seconds);
    /// Does what the pose that the character has now brings with it, such as a shot.
    void strike(const Roaming::Roamer& roamer);

    [[nodiscard]] bool isAiming() const noexcept;
    /// What there is to look at for someone who aims or is about to pick the weapon up.
    [[nodiscard]] std::optional<Junk::Core::Vec3> pointOfInterest(const Roaming::Roamer& roamer) const;
    /// The target that the player most likely wants to aim at with the character there and `camera` turned like that.
    [[nodiscard]] std::optional<Junk::Core::Vec3> likelyTarget(
        const Roaming::Roamer& roamer,
        const Roaming::FollowCamera& camera) const;

private:
    /// Where the character stands to pick the weapon up.
    [[nodiscard]] Junk::Animation::Standing before() const;
    [[nodiscard]] bool isNear(const Roaming::Roamer& roamer) const;
    /// What `camera` looks at, or a target if that is nearly there.
    [[nodiscard]] Junk::Core::Vec3 seenIn(const Roaming::FollowCamera& camera, const Roaming::Roamer& roamer) const;
    void shoot(const Roaming::Roamer& roamer);
    /// Hits what the blade has gone through since the last call.
    void sweep(const Roaming::Roamer& roamer);
    void hit(const Driving::Blow& blow);
    void report(bool isNear);

    Surroundings m_surroundings;
    Driving::Obstacle m_table;
    std::vector<Driving::Obstacle> m_targets;
    std::mt19937 m_random{std::random_device{}()};
    std::optional<WeaponHandling> m_handling{};
    std::optional<Roaming::Approach> m_approach{};
    /// Whether the weapon is put aside while the character needs its hands.
    bool m_isTucked = false;
    /// How far the character has turned to what it aims at, from 0 to 1, and where that is.
    float m_aims = 0.0f;
    Junk::Core::Vec3 m_aimsAt{};
    /// Where the end and the middle of the blade were, and whether the stroke has hit something.
    std::optional<std::array<Junk::Core::Vec3, 2>> m_blade{};
    bool m_hasHit = false;
    std::string m_reported;
};

}  // namespace MakersDozen::CharacterCreator
