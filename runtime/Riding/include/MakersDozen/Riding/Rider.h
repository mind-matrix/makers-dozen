#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "Junk/Animation/InertialBlend.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Creator/SteeredMotion.h"
#include "MakersDozen/Riding/Boarding.h"
#include "MakersDozen/Riding/Mount.h"
#include "MakersDozen/Riding/RiderFigure.h"
#include "MakersDozen/Vehicles/DriverPlace.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Vehicles/VehicleShape.h"

namespace MakersDozen::Riding {

/// A character that gets into a vehicle, drives it and gets out again: hands and feet go along with the controls, and
/// the body gives way to how the vehicle moves. A seat without a vehicle, as `seatPlaceOf` has it, does as well.
class Rider final : public Creator::SteeredMotionInterface {
public:
    enum class Doing : std::uint8_t {
        BOARDING,
        SITTING,
        LEAVING,
        /// Standing beside the vehicle again.
        GONE,
    };

    /// For a body that `figure`, which has to outlive this, has the measures of, and a vehicle that looks like
    /// `recipe`.
    Rider(const RiderFigure& figure, const Vehicles::VehicleRecipe& recipe);
    /// For something that is as `place` tells and has no wheel to turn.
    Rider(const RiderFigure& figure, const Vehicles::DriverPlace& place);

    /// Where the character stands to get in, in the space of the vehicle, on a floor `ground` metres above its origin.
    [[nodiscard]] Junk::Animation::Standing spot(float ground) const;

    /// Gets in from standing at `standing`, in the world, with the places under the balls of the feet at `balls` and
    /// the body as `before` moves it, which has to outlive the getting in.
    void board(
        const Mount& mount,
        const Junk::Animation::Standing& standing,
        const std::array<Junk::Core::Transform, 2>& balls,
        const Creator::SteeredMotionInterface& before);
    /// Sits at once.
    void sit(const Mount& mount);
    /// Gets out to stand at `standing`, in the world, as `after` moves the body, which has to outlive the getting out.
    void
    leave(const Mount& mount, const Junk::Animation::Standing& standing, const Creator::SteeredMotionInterface& after);

    /// Goes on for `seconds` with the vehicle at `mount`. While someone gets in or out it should not go anywhere.
    void advance(float seconds, const Mount& mount);

    [[nodiscard]] Doing doing() const noexcept;
    /// The driver's door, and how far it stands open, from 0 to 1.
    [[nodiscard]] Vehicles::Part door() const noexcept;
    [[nodiscard]] float doorOpen() const;
    /// Where the character is.
    [[nodiscard]] const Creator::CharacterPlace& place() const noexcept;
    [[nodiscard]] const Vehicles::DriverPlace& driverPlace() const noexcept;

    void sample(std::span<Junk::Core::Transform> pose) const override;
    [[nodiscard]] std::uint32_t momentIn(float seconds) const override;
    void sampleMoment(std::uint32_t moment, std::span<Junk::Core::Transform> pose) const override;
    [[nodiscard]] float footing() const override;
    [[nodiscard]] std::array<Creator::SteeredHand, 2> hands() const override;
    [[nodiscard]] std::array<Creator::SteeredFoot, 2> feet() const override;

private:
    /// Where a limb is on the way from one touch to the next.
    struct Reached {
        Junk::Core::Transform m_place{};
        /// How much it holds on to something other than its shoulder, from 0 to 1.
        float m_holds = 0.0f;
        /// How far it is on the way to turning around a bar with its forearm, from 0 to 1.
        float m_rolls = 0.0f;
        float m_out = 0.0f;
        float m_hangs = 0.0f;
        /// How far a hand can slide along what it holds, in the world.
        Junk::Core::Vec3 m_slides{};
        /// How far the fingers are around or on the control, from 0 to 1.
        float m_grasp = 0.0f;
    };

    Rider(const RiderFigure& figure, const Vehicles::DriverPlace& place, const Vehicles::RigPart& wheel);

    void begin(const Mount& mount, const BoardingSpot& spot);
    /// Works out how the body is held at the time `m_time` of getting in.
    void hold(const Mount& mount, float seconds);
    /// Moves on what gives way to how the vehicle moves.
    void giveWay(const Mount& mount, float seconds);
    /// The steering wheel turned only as far as hands stay on it.
    void steerWithin(Mount& mount);
    [[nodiscard]] Reached reachedBy(
        std::span<const Touch> touches,
        const Mount& mount,
        const Junk::Core::Transform& frame,
        const Junk::Core::Vec3& shoulder,
        const Junk::Core::Quat& upright) const;
    [[nodiscard]] Junk::Core::Transform placeOf(
        const Touch& touch,
        const Mount& mount,
        const Junk::Core::Vec3& shoulder,
        const Junk::Core::Quat& upright) const;
    /// Has the hands slide along what they hold, and bends the back, until the arms are long enough. Returns how far
    /// each hand slides.
    std::array<Junk::Core::Vec3, 2> leanToReach(std::array<Reached, 2> hands);
    /// Turns the hand of `side` around the bar that it holds until it goes along with its forearm.
    void rollOnBar(std::size_t side);
    /// Lifts the foot that stands beside a cycle to its peg while the cycle goes.
    void liftFoot(const Mount& mount, float seconds, Reached& foot);
    /// How far the character is moved by this, against `m_other`, from 0 to 1.
    [[nodiscard]] float share() const;

    const RiderFigure& m_figure;
    Vehicles::DriverPlace m_place;
    Vehicles::RigPart m_wheel{};
    std::array<Creator::FingerTurns, 2> m_fingers{};
    std::array<Creator::FingerTurns, 2> m_onHandle{};

    Doing m_doing = Doing::GONE;
    float m_time = 0.0f;
    BoardingPlan m_plan;
    const Creator::SteeredMotionInterface* m_other = nullptr;
    /// The vehicle when the character stood beside it, which its first and last steps go by.
    Junk::Core::Transform m_beside{};

    /// In the world.
    RiderPose m_pose{};
    std::array<Reached, 2> m_held{};
    Creator::CharacterPlace m_character{};

    /// How far the wheel is turned, in radians, over more than one turn.
    float m_turned = 0.0f;
    Junk::Core::Vec3 m_velocity{};
    /// How the vehicle speeds up in its own space, in metres a second squared, and how the body sways for that.
    Junk::Core::Vec3 m_push{};
    Junk::Animation::Settling m_sway{};
    float m_footUp = 0.0f;
};

}  // namespace MakersDozen::Riding
