#pragma once

#include "Junk/Core/Aabb.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/Camera.h"

namespace MakersDozen::CharacterCreator {

/// The part of the picture the character is shown in, where the creator's panel leaves room: its centre in normalized
/// device coordinates (-1 to 1, +x right, +y up) and its width and height as fractions of the picture's.
struct ViewArea {
    Junk::Core::Vec2 m_centre{};
    Junk::Core::Vec2 m_size{1.0f, 1.0f};
};

/// A camera circling a character on a turntable, looking at it slightly from above with +Y up: at yaw 0 it sits on the
/// character's +Z side, facing it. The character is kept centred in a `ViewArea`, at the distance where the sphere
/// around its bounds fits that area, times a zoom factor.
class TurntableCamera final {
public:
    /// The camera's vertical field of view.
    static constexpr float FIELD_OF_VIEW_RADIANS = 0.6f;
    /// How far above the character's centre the camera looks down from.
    static constexpr float PITCH_RADIANS = 0.12f;
    /// The closest and farthest zoom factors, as multiples of the framed distance.
    static constexpr float MIN_ZOOM = 0.4f;
    static constexpr float MAX_ZOOM = 3.0f;
    /// How quickly `follow` catches up with a character that outgrows the frame, and how slowly it closes in on one
    /// that shrinks: the time constants of its exponential approach.
    static constexpr float GROW_SECONDS = 0.2f;
    static constexpr float SETTLE_SECONDS = 2.0f;

    /// Centres the camera on `bounds` (a unit box around the origin when empty) and resets the yaw and zoom.
    void frame(const Junk::Core::Aabb& bounds);

    /// Moves the framing toward `bounds` over `seconds`, keeping the yaw and zoom: within about `GROW_SECONDS` when
    /// the sphere around `bounds` is larger than the framed one, and about `SETTLE_SECONDS` when it is smaller, so an
    /// arm raised for a moment does not make the camera bob. Ignores empty bounds and a time that is not positive.
    void follow(const Junk::Core::Aabb& bounds, float seconds);
    /// Shows the character in `area` of a picture whose width is `aspect` times its height. Keeps the yaw and zoom.
    /// An aspect that is not positive is taken as 1, and an area side that is not positive as the whole picture.
    void setView(float aspect, const ViewArea& area);

    /// Turns the camera around the character by `radians`, wrapping within a whole turn.
    void turn(float radians);

    /// Multiplies the zoom factor by `factor`, keeping it between `MIN_ZOOM` and `MAX_ZOOM`. A factor that is not
    /// positive is ignored.
    void zoom(float factor);

    /// The camera's transform: on the turntable, looking along its axis at the point that puts the character's centre
    /// at the view area's centre.
    [[nodiscard]] Junk::Core::Transform transform() const;

    /// A perspective camera with `FIELD_OF_VIEW_RADIANS` whose near and far planes enclose the character.
    [[nodiscard]] Junk::Render::Camera camera() const;

    /// The distance from the camera to the character's centre along its axis.
    [[nodiscard]] float distance() const noexcept;

    [[nodiscard]] float yaw() const noexcept;

private:
    Junk::Core::Vec3 m_centre{};
    float m_radius = 1.0f;
    float m_aspect = 1.0f;
    ViewArea m_area{};
    float m_yaw = 0.0f;
    float m_zoom = 1.0f;
};

}  // namespace MakersDozen::CharacterCreator
