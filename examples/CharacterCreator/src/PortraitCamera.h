#pragma once

#include <optional>
#include <string_view>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/Camera.h"

namespace MakersDozen::CharacterCreator {

/// Where the parts of a character are that a portrait frames, in world space.
struct Sitter {
    /// The point between the eyes.
    Junk::Core::Vec3 m_eyes{};
    float m_height = 1.75f;
    /// How large the head is against the template body's.
    float m_headScale = 1.0f;
};

/// What a portrait shows.
enum class PortraitView {
    FULL,
    UPPER,
    FACE,
    HAIR,
    LEGS,
    /// The hands in front of the body and what is next to them, seen from above.
    HANDS,
};

/// The view called `name`: `full`, `upper`, `face`, `hair`, `legs` or `hands`.
[[nodiscard]] std::optional<PortraitView> portraitView(std::string_view name) noexcept;

/// The part of a picture nothing covers, as shares of its width and height from its top left corner.
struct ClearArea {
    float m_left = 0.0f;
    float m_top = 0.0f;
    float m_right = 1.0f;
    float m_bottom = 1.0f;
};

/// A photographer's camera with a long lens that circles a character, frames a part of it in the clear area of the
/// picture and glides when it is moved.
class PortraitCamera final {
public:
    /// Frames `view`, gliding there, and forgets any zoom and pan.
    void frame(PortraitView view) noexcept;

    void setSitter(const Sitter& sitter) noexcept;

    /// Shows the framed part in `area` of a picture whose width is `aspect` times its height.
    void setPicture(float aspect, const ClearArea& area) noexcept;

    /// Turns around the character by `yaw` and rises by `pitch`, both in radians.
    void orbit(float yaw, float pitch) noexcept;

    /// Turns around the character the shorter way to `yaw`: 0 before it, a quarter turn at its left side.
    void turnTo(float yaw) noexcept;

    /// Multiplies the distance by `factor`, within limits that keep the camera off the skin and in the studio.
    void zoom(float factor) noexcept;

    /// Slides the character by `across` and `up`, in picture heights.
    void pan(float across, float up) noexcept;

    /// Glides on by `seconds`; at once when `seconds` is negative.
    void advance(float seconds) noexcept;

    [[nodiscard]] Junk::Core::Transform transform() const;
    [[nodiscard]] Junk::Render::Camera lens() const;
    /// The distance to the point looked at.
    [[nodiscard]] float distance() const noexcept;
    /// The distance it glides to.
    [[nodiscard]] float goalDistance() const noexcept;
    [[nodiscard]] float yaw() const noexcept;

private:
    /// Where the camera looks from and to.
    struct Stand {
        Junk::Core::Vec3 m_focus{};
        float m_distance = 4.0f;
        float m_yaw = 0.0f;
        float m_pitch = 0.0f;
    };

    [[nodiscard]] Stand wanted() const;
    /// The pitch now, raised where the eye would otherwise sink into the floor.
    [[nodiscard]] float pitchOverFloor() const;

    Sitter m_sitter{};
    PortraitView m_view = PortraitView::FULL;
    float m_aspect = 1.0f;
    ClearArea m_area{};
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
    float m_zoom = 1.0f;
    Junk::Core::Vec2 m_pan{};
    Stand m_now{};
};

}  // namespace MakersDozen::CharacterCreator
