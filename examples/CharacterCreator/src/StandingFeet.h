#pragma once

#include <array>

#include "Junk/Core/Transform.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Riding/RiderFigure.h"

namespace MakersDozen::CharacterCreator {

/// Where the places under the balls of the left and the right foot are in the world, for a character with the measures
/// of `figure` that is at `place` and held as `animator` last had it.
[[nodiscard]] std::array<Junk::Core::Transform, 2> standingFeet(
    const Riding::RiderFigure& figure,
    const Creator::BodySpace& space,
    const Creator::Animator& animator,
    const Creator::CharacterPlace& place);

}  // namespace MakersDozen::CharacterCreator
