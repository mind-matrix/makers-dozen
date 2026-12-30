#include "ShowCamera.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

#include "Junk/Core/Quat.h"
#include "MakersDozen/Vehicles/Showroom.h"

namespace MakersDozen::VehicleCreator {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float HALF_TURN = std::numbers::pi_v<float>;
constexpr float LOWEST_PITCH = -0.05f;
constexpr float HIGHEST_PITCH = 1.50f;
constexpr float LEAST_DISTANCE = 1.0e-3f;
constexpr float CLOSEST = 0.25f;
/// The farthest a player can go away, unless a view is farther away by itself, and against how far away that is.
constexpr float FARTHEST = 40.0f;
constexpr float FARTHER = 1.5f;
constexpr float LOWEST_EYE = 0.12f;
constexpr float FIELD_OF_VIEW = 0.50f;
/// How far the camera looks up and down from within, how much it narrows and widens its lens, and the widest lens.
constexpr float LOWEST_LOOK = 1.20f;
constexpr float HIGHEST_LOOK = -0.90f;
constexpr float NARROWEST = 0.30f;
constexpr float WIDEST = 1.50f;
constexpr float WIDEST_FIELD_OF_VIEW = 1.75f;
constexpr float CABIN_EXPOSURE = 2.0f;
constexpr float MOST_PAN = 0.75f;
constexpr float GLIDE_RATE = 7.0f;
constexpr float TURN_RATE = 14.0f;
constexpr float NEAR_PLANE = 0.05f;
/// How far away the near plane is at least against what is shown.
constexpr float NEAR_SHARE = 0.01f;
constexpr float FAR_PLANE = 2.1f * Vehicles::COUNTRY_REACH;
/// Where a vehicle is seen from ahead of its left corner, and from behind the other.
constexpr float CORNER_YAW = 0.62f;
constexpr float REAR_YAW = HALF_TURN - 0.45f;
/// How much higher than a vehicle its picture is at most, in metres.
constexpr float MOST_HEADROOM = 2.1f;

/// Where a view is seen from, and what of the vehicle it shows: its middle, and its height and width, in metres.
struct Framing {
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
    Vec3 m_middle{};
    float m_height = 1.0f;
    float m_width = 1.0f;
    /// Whether the camera is at `m_middle` itself, and shows as much as `m_height` and `m_width` at a distance of 1.
    bool m_isWithin = false;
};

Framing framingOf(VehicleView view, const Exhibit& exhibit) {
    const float length = exhibit.m_nose - exhibit.m_tail;
    const float width = 2.0f * exhibit.m_halfWidth;
    const Vec3 middle{0.0f, 0.46f * exhibit.m_height, 0.5f * (exhibit.m_nose + exhibit.m_tail)};
    const auto framed = [&](float share) {
        return std::min(share * exhibit.m_height, exhibit.m_height + MOST_HEADROOM);
    };
    const auto seenFrom = [&](float yaw) { return std::abs(std::sin(yaw)) * length + std::abs(std::cos(yaw)) * width; };
    switch (view) {
        case VehicleView::WHOLE:
            return {CORNER_YAW, 0.16f, middle, framed(1.7f), std::max(1.22f * length, 1.06f * seenFrom(CORNER_YAW))};
        case VehicleView::FRONT:
            return {0.0f, 0.10f, middle, framed(1.6f), 1.7f * width};
        case VehicleView::SIDE:
            return {0.5f * HALF_TURN, 0.06f, middle, framed(1.6f), 1.22f * length};
        case VehicleView::REAR:
            return {REAR_YAW, 0.16f, middle, framed(1.7f), std::max(1.12f * length, 1.06f * seenFrom(REAR_YAW))};
        case VehicleView::TOP:
            return {0.5f * HALF_TURN, HIGHEST_PITCH, middle, 1.2f * width + 0.8f, 1.22f * length};
        case VehicleView::WHEEL: {
            const float size = 3.4f * exhibit.m_wheelRadius;
            return {0.5f * HALF_TURN - 0.35f, 0.12f, exhibit.m_wheel, size, size};
        }
        case VehicleView::CABIN: {
            const Vec3 eyes{
                exhibit.m_driverShare * exhibit.m_driver.x, exhibit.m_driver.y + 0.53f, exhibit.m_driver.z - 0.02f};
            return {HALF_TURN, exhibit.m_driverPitch, eyes, 1.2f, 1.0f, true};
        }
        case VehicleView::ENGINE: {
            const Vec3& least = exhibit.m_engine.min;
            const Vec3& most = exhibit.m_engine.max;
            const Vec3 bay{0.0f, std::lerp(least.y, most.y, 0.7f), std::lerp(least.z, most.z, 0.5f)};
            return {0.35f, 0.80f, bay, 1.1f * (most.z - least.z), 1.35f * (most.x - least.x)};
        }
    }
    return {};
}

float approach(float value, float goal, float share) {
    return value + (goal - value) * share;
}

ClearArea usable(const ClearArea& area) {
    return area.m_right > area.m_left && area.m_bottom > area.m_top ? area : ClearArea{};
}

/// How far the middle of `area` is from that of the picture, to the right and up, in picture heights.
Vec2 middleOf(const ClearArea& area, float aspect) {
    return {((area.m_left + area.m_right) * 0.5f - 0.5f) * aspect, 0.5f - (area.m_top + area.m_bottom) * 0.5f};
}

}  // namespace

std::optional<VehicleView> vehicleView(std::string_view name) noexcept {
    constexpr std::array<std::pair<std::string_view, VehicleView>, 8> VIEWS{{
        {"whole", VehicleView::WHOLE},
        {"front", VehicleView::FRONT},
        {"side", VehicleView::SIDE},
        {"rear", VehicleView::REAR},
        {"top", VehicleView::TOP},
        {"wheel", VehicleView::WHEEL},
        {"cabin", VehicleView::CABIN},
        {"engine", VehicleView::ENGINE},
    }};
    const auto found = std::ranges::find(VIEWS, name, &std::pair<std::string_view, VehicleView>::first);
    return found == VIEWS.end() ? std::nullopt : std::optional(found->second);
}

Vec3 slidIntoArea(
    const Junk::Core::Transform& stand,
    float distance,
    float fieldOfView,
    float aspect,
    const ClearArea& area) {
    const Vec2 middle = middleOf(usable(area), aspect);
    const float pictureHeight = 2.0f * std::tan(fieldOfView * 0.5f) * distance;
    Vec3 eye =
        stand.translation - rotate(stand.rotation, Vec3{middle.x * pictureHeight, middle.y * pictureHeight, 0.0f});
    eye.y = std::max(eye.y, LOWEST_EYE);
    return eye;
}

void ShowCamera::show(VehicleView view) noexcept {
    const Framing framing = framingOf(view, m_exhibit);
    m_view = view;
    m_yaw += std::remainder(framing.m_yaw - m_yaw, 2.0f * HALF_TURN);
    m_pitch = framing.m_pitch;
    m_zoom = 1.0f;
    m_pan = {};
}

void ShowCamera::setExhibit(const Exhibit& exhibit) noexcept {
    m_exhibit = exhibit;
}

void ShowCamera::setPicture(float aspect, const ClearArea& area) noexcept {
    m_aspect = aspect > 0.0f ? aspect : 1.0f;
    m_area = usable(area);
}

void ShowCamera::orbit(float yaw, float pitch) noexcept {
    if (framingOf(m_view, m_exhibit).m_isWithin) {
        m_yaw -= yaw;
        m_pitch = std::clamp(m_pitch - pitch, HIGHEST_LOOK, LOWEST_LOOK);
        return;
    }
    m_yaw += yaw;
    m_pitch = std::clamp(m_pitch + pitch, LOWEST_PITCH, HIGHEST_PITCH);
}

void ShowCamera::zoom(float factor) noexcept {
    if (!(factor > 0.0f)) {
        return;
    }
    if (framingOf(m_view, m_exhibit).m_isWithin) {
        m_zoom = std::clamp(m_zoom * factor, NARROWEST, WIDEST);
        return;
    }
    const float framed = wanted().m_distance / m_zoom;
    m_zoom = std::clamp(m_zoom * factor, CLOSEST / framed, std::max(FARTHEST / framed, FARTHER));
}

void ShowCamera::pan(float across, float up) noexcept {
    m_pan.x = std::clamp(m_pan.x + across * m_zoom, -MOST_PAN, MOST_PAN);
    m_pan.y = std::clamp(m_pan.y + up * m_zoom, -MOST_PAN, MOST_PAN);
}

ShowCamera::Stand ShowCamera::wanted() const {
    const Framing framing = framingOf(m_view, m_exhibit);
    const float clearHeight = m_area.m_bottom - m_area.m_top;
    const float clearWidth = (m_area.m_right - m_area.m_left) * m_aspect;
    const float size = std::max(framing.m_height / clearHeight, framing.m_width / clearWidth);
    const Vec2 middle = middleOf(m_area, m_aspect);
    if (framing.m_isWithin) {
        const float slope = std::min(size * m_zoom, 2.0f * std::tan(WIDEST_FIELD_OF_VIEW * 0.5f));
        return {
            .m_focus = framing.m_middle,
            .m_distance = 0.0f,
            .m_yaw = m_yaw + std::atan((middle.x + m_pan.x) * slope),
            .m_pitch = m_pitch + std::atan((middle.y + m_pan.y) * slope),
            .m_fieldOfView = 2.0f * std::atan(slope * 0.5f),
            .m_exposure = CABIN_EXPOSURE};
    }
    const float slope = 2.0f * std::tan(FIELD_OF_VIEW * 0.5f);
    const float framed = size / slope;
    const float distance = std::clamp(framed * m_zoom, CLOSEST, std::max(FARTHEST, FARTHER * framed));
    const float across = (middle.x * distance + m_pan.x * distance / m_zoom) * slope;
    const float up = (middle.y * distance + m_pan.y * distance / m_zoom) * slope;
    const Quat turn =
        Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, m_yaw) * Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -m_pitch);
    return {
        .m_focus = framing.m_middle - rotate(turn, Vec3{across, up, 0.0f}),
        .m_distance = distance,
        .m_yaw = m_yaw,
        .m_pitch = m_pitch,
        .m_fieldOfView = FIELD_OF_VIEW};
}

void ShowCamera::advance(float seconds) noexcept {
    const Stand goal = wanted();
    const float share = seconds < 0.0f ? 1.0f : 1.0f - std::exp(-GLIDE_RATE * seconds);
    const float turnShare = seconds < 0.0f ? 1.0f : 1.0f - std::exp(-TURN_RATE * seconds);
    m_now.m_focus = m_now.m_focus + (goal.m_focus - m_now.m_focus) * share;
    m_now.m_distance = approach(m_now.m_distance, goal.m_distance, share);
    m_now.m_fieldOfView = approach(m_now.m_fieldOfView, goal.m_fieldOfView, share);
    m_now.m_exposure = approach(m_now.m_exposure, goal.m_exposure, share);
    m_now.m_yaw = approach(m_now.m_yaw, goal.m_yaw, turnShare);
    m_now.m_pitch = approach(m_now.m_pitch, goal.m_pitch, turnShare);
}

Junk::Core::Transform ShowCamera::transform() const {
    const float rise =
        std::clamp((LOWEST_EYE - m_now.m_focus.y) / std::max(m_now.m_distance, LEAST_DISTANCE), -1.0f, 1.0f);
    const float pitch = std::max(m_now.m_pitch, std::asin(rise));
    const Quat turn =
        Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, m_now.m_yaw) * Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -pitch);
    return {.translation = m_now.m_focus + rotate(turn, Vec3{0.0f, 0.0f, m_now.m_distance}), .rotation = turn};
}

Junk::Render::Camera ShowCamera::lens() const {
    return {
        .verticalFovRadians = m_now.m_fieldOfView,
        .nearZ = std::max(NEAR_PLANE, NEAR_SHARE * m_now.m_distance),
        .farZ = FAR_PLANE};
}

float ShowCamera::exposure() const noexcept {
    return m_now.m_exposure;
}

}  // namespace MakersDozen::VehicleCreator
