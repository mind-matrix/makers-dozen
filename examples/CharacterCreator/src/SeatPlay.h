#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "CreatorPortInterface.h"
#include "Junk/Animation/PathForecast.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Riding/Mount.h"
#include "MakersDozen/Riding/Rider.h"
#include "MakersDozen/Riding/RiderFigure.h"
#include "MakersDozen/Roaming/Approach.h"
#include "MakersDozen/Roaming/Roamer.h"

namespace MakersDozen::CharacterCreator {

/// The benches of the test ground, on which the character sits down and gets up from again.
class SeatPlay final {
public:
    /// What sitting has to do with. All of it must outlive it.
    struct Surroundings {
        CreatorPortInterface& m_port;
        const Creator::BodySpace& m_space;
        Creator::Animator& m_animator;
        /// Has the measures of the character.
        const Riding::RiderFigure& m_figure;
    };

    explicit SeatPlay(const Surroundings& surroundings);

    /// Takes the seats among `obstacles` for those there are. Nobody sits then.
    void layOut(std::span<const Driving::Obstacle> obstacles);
    /// Forgets who sits, whose body has changed.
    void leaveAtOnce();

    /// What the character on foot does for the next `seconds`, given what the player wants. `uses` is whether the
    /// player asked to sit down or to get up since the last call.
    [[nodiscard]] Roaming::RoamWish
    steer(const Roaming::RoamWish& wish, bool uses, Roaming::Roamer& roamer, float seconds);
    /// Moves someone who sits, or is about to or gets up, on by `seconds`.
    void advance(float seconds, const Roaming::Roamer& roamer);

    /// Whether the character can sit down from where it stands.
    [[nodiscard]] bool isWithinReach() const noexcept;
    /// Whether the character sits, or is about to or gets up, so that this moves it.
    [[nodiscard]] bool isTaken() const noexcept;
    /// Where the character is while the seat is taken.
    [[nodiscard]] const Creator::CharacterPlace& sitter() const noexcept;

private:
    enum class State : std::uint8_t {
        FAR,
        NEAR,
        /// The character walks to where it sits down.
        APPROACHED,
        TAKEN,
        LEFT,
    };

    /// The seat closest to `place`, if one is close enough to walk up to, with the origin on the floor under the hips
    /// of whoever sits there.
    [[nodiscard]] std::optional<Driving::Obstacle> seatNear(const Junk::Core::Vec3& place) const;
    void sitDown(const Roaming::Roamer& roamer);
    void report();

    Surroundings m_surroundings;
    std::vector<Driving::Obstacle> m_seats;
    State m_state = State::FAR;
    std::optional<Roaming::Approach> m_approach{};
    /// The seat that the character walks up to or sits on.
    Riding::Mount m_seat{};
    std::unique_ptr<Riding::Rider> m_sitter;
    std::string m_reported;
};

}  // namespace MakersDozen::CharacterCreator
