#include "StandingFeet.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

#include "Junk/Core/Transform.h"

namespace MakersDozen::CharacterCreator {

namespace {

using Junk::Core::Transform;

constexpr std::array<std::string_view, 2> ANKLES{"foot.L", "foot.R"};

}  // namespace

std::array<Transform, 2> standingFeet(
    const Riding::RiderFigure& figure,
    const Creator::BodySpace& space,
    const Creator::Animator& animator,
    const Creator::CharacterPlace& place) {
    const Transform character{.translation = place.m_position, .rotation = turnOf(place)};
    std::array<Transform, 2> balls{};
    for (std::size_t side = 0; side < balls.size(); ++side) {
        const std::optional<std::size_t> ankle = space.findJoint(ANKLES[side]);
        const Transform at = ankle.has_value() ? animator.globals()[*ankle] : Transform{};
        balls[side] = figure.ballOf(side, compose(character, at));
    }
    return balls;
}

}  // namespace MakersDozen::CharacterCreator
