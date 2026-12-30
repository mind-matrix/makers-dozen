#pragma once

#include <optional>
#include <string_view>

#include "Junk/Core/Aabb.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/Camera.h"

namespace MakersDozen::VehicleCreator {

/// What of a vehicle the camera shows, and from where.
enum class VehicleView {
    /// All of it, from ahead of its left corner.
    WHOLE,
    FRONT,
    SIDE,
    REAR,
    /// All of it, from above.
    TOP,
    /// The left front wheel.
    WHEEL,
    /// The dashboard, from between the seats, or what is ahead of the one who steers a boat.
    CABIN,
    /// What is under the bonnet, from above the nose.
    ENGINE,
};

/// The view named `"whole"`, `"front"`, `"side"`, `"rear"`, `"top"`, `"wheel"`, `"cabin"` or `"engine"`,
/// or `std::nullopt`.
[[nodiscard]] std::optional<VehicleView> vehicleView(std::string_view name) noexcept;

/// The measures of a vehicle that stands at the origin and looks along +z, in metres, with its wings and rotors.
struct Exhibit {
    float m_nose = 2.3f;
    float m_tail = -2.4f;
    float m_halfWidth = 0.9f;
    float m_height = 1.45f;
    /// The middle of its left front wheel.
    Junk::Core::Vec3 m_wheel{0.78f, 0.33f, 1.4f};
    float m_wheelRadius = 0.33f;
    /// The middle of the driver's hips.
    Junk::Core::Vec3 m_driver{0.37f, 0.50f, -0.1f};
    /// How far across the camera is in the cabin, from 0 for the middle of the vehicle to 1 for its driver.
    float m_driverShare = 0.35f;
    /// How far down its driver looks at the instruments, in radians.
    float m_driverPitch = 0.22f;
    /// What its engine and all around it fill.
    Junk::Core::Aabb m_engine{{-0.7f, 0.2f, 0.9f}, {0.7f, 0.95f, 2.1f}};
};

/// The part of the picture nothing covers, as shares of its width and height from its top left corner.
struct ClearArea {
    float m_left = 0.0f;
    float m_top = 0.0f;
    float m_right = 1.0f;
    float m_bottom = 1.0f;
};

/// Where a camera that stands at `stand` has to go, without turning, for what is `distance` ahead of it to move from
/// the middle of the whole picture to the middle of `area`. `fieldOfView` is the picture's from top to bottom, in
/// radians, and `aspect` its width over its height. An `area` without any width or height counts as the whole picture.
/// The camera stays above the floor.
[[nodiscard]] Junk::Core::Vec3 slidIntoArea(
    const Junk::Core::Transform& stand,
    float distance,
    float fieldOfView,
    float aspect,
    const ClearArea& area);

/// Goes around a vehicle in a showroom and keeps what it shows in the part of the picture that nothing covers. In the
/// cabin it stays in its place and looks around instead.
class ShowCamera final {
public:
    /// Shows `view` from where it is seen best, gliding there.
    void show(VehicleView view) noexcept;
    void setExhibit(const Exhibit& exhibit) noexcept;
    /// `aspect` is the picture's width over its height.
    void setPicture(float aspect, const ClearArea& area) noexcept;

    /// Goes around the vehicle by `yaw`, anticlockwise seen from above, and rises by `pitch`, in radians. In the cabin
    /// it turns the other way, so that what is seen moves the same way in the picture.
    void orbit(float yaw, float pitch) noexcept;
    /// Moves closer for factors below 1, or narrows its lens in the cabin.
    void zoom(float factor) noexcept;
    /// Slides the vehicle across the picture, in picture heights.
    void pan(float across, float up) noexcept;

    /// Glides on for `seconds`; negative ones finish the glide.
    void advance(float seconds) noexcept;

    [[nodiscard]] Junk::Core::Transform transform() const;
    [[nodiscard]] Junk::Render::Camera lens() const;
    /// How bright the picture is to be, with 1 for what stands in the light.
    [[nodiscard]] float exposure() const noexcept;

private:
    struct Stand {
        Junk::Core::Vec3 m_focus{0.0f, 0.7f, 0.0f};
        float m_distance = 9.0f;
        float m_yaw = 0.0f;
        float m_pitch = 0.0f;
        float m_fieldOfView = 0.5f;
        float m_exposure = 1.0f;
    };

    [[nodiscard]] Stand wanted() const;

    VehicleView m_view = VehicleView::WHOLE;
    Exhibit m_exhibit{};
    float m_aspect = 1.0f;
    ClearArea m_area{};
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
    float m_zoom = 1.0f;
    Junk::Core::Vec2 m_pan{};
    Stand m_now{};
};

}  // namespace MakersDozen::VehicleCreator
