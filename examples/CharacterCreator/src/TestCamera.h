#pragma once

#include "Junk/Core/Transform.h"
#include "Junk/Render/Camera.h"
#include "MakersDozen/Driving/ChaseCamera.h"
#include "MakersDozen/Roaming/FollowCamera.h"

namespace MakersDozen::CharacterCreator {

/// Looks at the character on foot and at the vehicle that it drives, and takes a moment to get from one to the other.
class TestCamera final {
public:
    [[nodiscard]] Roaming::FollowCamera& onFoot() noexcept;
    [[nodiscard]] const Roaming::FollowCamera& onFoot() const noexcept;
    [[nodiscard]] Driving::ChaseCamera& riding() noexcept;

    /// Looks at the vehicle from now on, or at the character, and goes there at once or in a moment.
    void ride(bool rides, bool atOnce) noexcept;
    void advance(float seconds) noexcept;

    /// Turns the camera that shows the picture, and moves it closer or away.
    void orbit(float yaw, float pitch) noexcept;
    void zoom(float factor) noexcept;

    [[nodiscard]] Junk::Core::Transform transform() const;
    [[nodiscard]] Junk::Render::Camera lens() const;

private:
    Roaming::FollowCamera m_onFoot;
    Driving::ChaseCamera m_riding;
    bool m_rides = false;
    /// How far it is on the way from the character to the vehicle, from 0 to 1.
    float m_share = 0.0f;
};

}  // namespace MakersDozen::CharacterCreator
