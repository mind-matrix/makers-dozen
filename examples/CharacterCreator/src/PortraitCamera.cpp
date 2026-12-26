#include "PortraitCamera.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

#include "Junk/Core/Quat.h"

namespace MakersDozen::CharacterCreator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Vec3;

constexpr float FIELD_OF_VIEW = 0.42f;
constexpr float LOWEST_PITCH = -0.35f;
constexpr float HIGHEST_PITCH = 1.10f;
constexpr float CLOSEST = 0.24f;
constexpr float FARTHEST = 11.0f;
constexpr float LOWEST_EYE = 0.06f;
constexpr float GLIDE_RATE = 7.0f;
constexpr float REACH_BEHIND = 1.6f;
constexpr float LEAST_NEAR = 0.05f;
constexpr float FAR_PLANE = 60.0f;

/// The part of a sitter a view shows: its middle, its height and width, in metres, and from how far above it is seen,
/// in radians.
struct Framing {
    Vec3 m_middle{};
    float m_height = 1.0f;
    float m_width = 1.0f;
    float m_raised = 0.0f;
};

Framing framingOf(PortraitView view, const Sitter& sitter) {
    const float head = sitter.m_headScale;
    const Vec3 eyes = sitter.m_eyes;
    const float tall = sitter.m_height;
    switch (view) {
        case PortraitView::FULL:
            return {{0.0f, tall * 0.505f, 0.0f}, tall * 1.15f, tall * 0.62f};
        case PortraitView::UPPER:
            return {{0.0f, eyes.y - 0.215f * head, eyes.z * 0.4f}, 0.80f * head, 0.60f * head};
        case PortraitView::FACE:
            return {{eyes.x * 0.5f, eyes.y - 0.018f * head, eyes.z * 0.7f}, 0.345f * head, 0.26f * head};
        case PortraitView::HAIR:
            return {{0.0f, eyes.y - 0.050f * head, eyes.z - 0.10f}, 0.55f * head, 0.42f * head};
        case PortraitView::LEGS:
            return {{0.0f, tall * 0.27f, 0.0f}, tall * 0.62f, tall * 0.42f};
        case PortraitView::HANDS:
            return {{0.0f, tall * 0.60f, tall * 0.13f}, tall * 0.46f, tall * 0.50f, 0.30f};
    }
    return {};
}

/// How far along the line of sight the floor enters at the bottom of the picture.
float floorDistance(float eyeHeight, float pitch) {
    const float fall = std::sin(pitch) + std::tan(FIELD_OF_VIEW * 0.5f) * std::cos(pitch);
    return fall > 0.0f ? eyeHeight / fall : FAR_PLANE;
}

float approach(float value, float goal, float share) {
    return value + (goal - value) * share;
}

}  // namespace

std::optional<PortraitView> portraitView(std::string_view name) noexcept {
    constexpr std::array<std::pair<std::string_view, PortraitView>, 6> VIEWS{{
        {"full", PortraitView::FULL},
        {"upper", PortraitView::UPPER},
        {"face", PortraitView::FACE},
        {"hair", PortraitView::HAIR},
        {"legs", PortraitView::LEGS},
        {"hands", PortraitView::HANDS},
    }};
    const auto found = std::ranges::find(VIEWS, name, &std::pair<std::string_view, PortraitView>::first);
    return found == VIEWS.end() ? std::nullopt : std::optional(found->second);
}

void PortraitCamera::frame(PortraitView view) noexcept {
    m_view = view;
    m_zoom = 1.0f;
    m_pan = {};
}

void PortraitCamera::setSitter(const Sitter& sitter) noexcept {
    m_sitter = sitter;
}

void PortraitCamera::setPicture(float aspect, const ClearArea& area) noexcept {
    m_aspect = aspect > 0.0f ? aspect : 1.0f;
    m_area = area.m_right > area.m_left && area.m_bottom > area.m_top ? area : ClearArea{};
}

void PortraitCamera::orbit(float yaw, float pitch) noexcept {
    m_yaw += yaw;
    m_pitch = std::clamp(m_pitch + pitch, LOWEST_PITCH, HIGHEST_PITCH);
}

void PortraitCamera::turnTo(float yaw) noexcept {
    m_yaw += std::remainder(yaw - m_yaw, 2.0f * std::numbers::pi_v<float>);
}

void PortraitCamera::zoom(float factor) noexcept {
    if (!(factor > 0.0f)) {
        return;
    }
    const float framed = wanted().m_distance / m_zoom;
    m_zoom = std::clamp(m_zoom * factor, CLOSEST / framed, FARTHEST / framed);
}

void PortraitCamera::pan(float across, float up) noexcept {
    const float limit = 0.75f;
    m_pan.x = std::clamp(m_pan.x + across * m_zoom, -limit, limit);
    m_pan.y = std::clamp(m_pan.y + up * m_zoom, -limit, limit);
}

PortraitCamera::Stand PortraitCamera::wanted() const {
    const Framing framing = framingOf(m_view, m_sitter);
    const float slope = std::tan(FIELD_OF_VIEW * 0.5f);
    const float clearHeight = m_area.m_bottom - m_area.m_top;
    const float clearWidth = (m_area.m_right - m_area.m_left) * m_aspect;
    const float distance =
        std::max(framing.m_height / clearHeight, framing.m_width / clearWidth) / (2.0f * slope) * m_zoom;
    const float held = std::clamp(distance, CLOSEST, FARTHEST);
    const float offCentreX = (m_area.m_left + m_area.m_right) * 0.5f - 0.5f;
    const float offCentreY = 0.5f - (m_area.m_top + m_area.m_bottom) * 0.5f;
    const float picture = 2.0f * slope * held;
    const float framed = held / m_zoom * 2.0f * slope;
    const Vec3 right{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
    const float across = offCentreX * m_aspect * picture + m_pan.x * framed;
    const float up = offCentreY * picture + m_pan.y * framed;
    return {
        .m_focus = framing.m_middle - right * across - Vec3{0.0f, up, 0.0f},
        .m_distance = held,
        .m_yaw = m_yaw,
        .m_pitch = std::clamp(m_pitch + framing.m_raised, LOWEST_PITCH, HIGHEST_PITCH)};
}

void PortraitCamera::advance(float seconds) noexcept {
    const Stand goal = wanted();
    const float share = seconds < 0.0f ? 1.0f : 1.0f - std::exp(-GLIDE_RATE * seconds);
    const float turnShare = seconds < 0.0f ? 1.0f : 1.0f - std::exp(-2.2f * GLIDE_RATE * seconds);
    m_now.m_focus = m_now.m_focus + (goal.m_focus - m_now.m_focus) * share;
    m_now.m_distance = approach(m_now.m_distance, goal.m_distance, share);
    m_now.m_yaw = approach(m_now.m_yaw, goal.m_yaw, turnShare);
    m_now.m_pitch = approach(m_now.m_pitch, goal.m_pitch, turnShare);
}

float PortraitCamera::pitchOverFloor() const {
    const float rise = std::clamp((LOWEST_EYE - m_now.m_focus.y) / m_now.m_distance, -1.0f, 1.0f);
    return std::max(m_now.m_pitch, std::asin(rise));
}

Junk::Core::Transform PortraitCamera::transform() const {
    const Quat turn = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, m_now.m_yaw) *
                      Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -pitchOverFloor());
    return {.translation = m_now.m_focus + rotate(turn, Vec3{0.0f, 0.0f, m_now.m_distance}), .rotation = turn};
}

Junk::Render::Camera PortraitCamera::lens() const {
    constexpr float MARGIN = 0.9f;
    const float floor = floorDistance(transform().translation.y, pitchOverFloor()) * MARGIN;
    return {
        .verticalFovRadians = FIELD_OF_VIEW,
        .nearZ = std::max(std::min(m_now.m_distance - REACH_BEHIND, floor), LEAST_NEAR),
        .farZ = FAR_PLANE};
}

float PortraitCamera::distance() const noexcept {
    return m_now.m_distance;
}

float PortraitCamera::goalDistance() const noexcept {
    return wanted().m_distance;
}

float PortraitCamera::yaw() const noexcept {
    return m_now.m_yaw;
}

}  // namespace MakersDozen::CharacterCreator
