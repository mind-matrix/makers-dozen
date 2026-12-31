#pragma once

#include <memory>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Roaming/RoamingMotion.h"

namespace MakersDozen::Roaming {

/// The motions of the Character Creator, for tests.
[[nodiscard]] inline const Creator::MotionLibrary& motionLibrary() {
    static const std::unique_ptr<Creator::MotionLibrary> LIBRARY =
        Creator::MotionLibrary::create(Creator::Testing::motionFile(), Creator::Testing::bodySpace());
    return *LIBRARY;
}

/// The recorded motion that the Character Creator ships.
[[nodiscard]] inline const std::shared_ptr<const RoamingMotion>& roamingMotion() {
    static const std::shared_ptr<const RoamingMotion> MOTION = RoamingMotion::create(
        *Creator::ArrayFile::create(Creator::Testing::readData("roaming.mdca")),
        Creator::Testing::bodySpace(),
        motionLibrary());
    return MOTION;
}

}  // namespace MakersDozen::Roaming
