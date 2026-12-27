#include "Interior.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "Junk/Core/Quat.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 X{1.0f, 0.0f, 0.0f};
constexpr float HIP_HEIGHT = 0.24f;
constexpr float SIDE_WALL = 0.10f;
/// How far the dashboard reaches back from the foot of the windscreen.
constexpr float DASH_DEPTH = 0.36f;
constexpr float DASH_BELOW = 0.045f;
/// The wall between the engine and the cabin: how far below the bonnet it ends, and how many points its top has.
constexpr float BULKHEAD_BELOW = 0.006f;
constexpr std::size_t BULKHEAD_POINTS = 13;
/// How far the sides of the footwell reach behind the front edge of the door.
constexpr float FOOTWELL_OVERLAP = 0.06f;
constexpr float WHEEL_RADIUS = 0.185f;
constexpr float COLUMN_TILT = 0.42f;
constexpr float SEAT_SHADE = 0.75f;
constexpr float FLOOR_SHADE = 0.35f;
constexpr float BAY_SHADE = 0.55f;

void addSeat(MeshDraft& draft, const Vec3& hips, float halfWide, float recline, std::size_t steps) {
    const Dress seat{Finish::SEAT};
    const Quat back = Quat::fromAxisAngle(X, -recline);
    const Vec3 hinge = hips + Vec3{0.0f, -0.06f, -0.17f};
    draft.addBox(
        hips + Vec3{0.0f, -0.09f, 0.06f},
        {halfWide, 0.075f, 0.26f},
        0.05f,
        steps,
        seat,
        Quat::fromAxisAngle(X, -0.10f),
        SEAT_SHADE);
    draft.addBox(
        hinge + rotate(back, Vec3{0.0f, 0.29f, 0.0f}),
        {0.94f * halfWide, 0.31f, 0.065f},
        0.05f,
        steps,
        seat,
        back,
        SEAT_SHADE);
    draft.addBox(
        hinge + rotate(back, Vec3{0.0f, 0.69f, 0.01f}),
        {std::min(0.125f, halfWide), 0.080f, 0.045f},
        0.035f,
        steps,
        seat,
        back,
        SEAT_SHADE);
    for (const float side : {-1.0f, 1.0f}) {
        const Vec3 bolster{side * 0.88f * halfWide, 0.24f, 0.045f};
        draft.addBox(hinge + rotate(back, bolster), {0.045f, 0.20f, 0.055f}, 0.035f, 1, seat, back, SEAT_SHADE);
    }
}

void addSteeringWheel(MeshDraft& draft, const InteriorPlan& plan, std::size_t segments) {
    const Quat turn = Quat::fromAxisAngle(X, std::asin(plan.m_column.y));
    std::vector<Vec3> rim;
    for (const float angle : evenly(0.0f, TURN, segments)) {
        rim.push_back(
            plan.m_steeringWheel +
            rotate(turn, Vec3{WHEEL_RADIUS * std::sin(angle), WHEEL_RADIUS * std::cos(angle), 0.0f}));
    }
    draft.addTube(rim, 0.015f, 8, {Finish::TRIM});
    draft.addBox(
        plan.m_steeringWheel + rotate(turn, Vec3{0.0f, 0.0f, 0.02f}),
        {0.062f, 0.055f, 0.028f},
        0.022f,
        2,
        {Finish::TRIM},
        turn);
    for (const Vec3& end : {Vec3{0.96f, 0.05f, 0.0f}, Vec3{-0.96f, 0.05f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}}) {
        const Vec3 middle =
            plan.m_steeringWheel + rotate(turn, end * (0.55f * WHEEL_RADIUS) + Vec3{0.0f, 0.0f, 0.008f});
        const Vec3 half = end.x == 0.0f ? Vec3{0.018f, 0.075f, 0.008f} : Vec3{0.075f, 0.018f, 0.008f};
        draft.addBox(middle, half, 0.007f, 1, {Finish::STEEL}, turn);
    }
}

void addScreen(
    MeshDraft& draft,
    const Vec3& middle,
    const Quat& turn,
    float halfWide,
    float halfHigh,
    std::uint32_t pattern) {
    const auto screen = [&](float across, float up) {
        return SheetPoint{
            middle + rotate(turn, Vec3{across * halfWide, up * halfHigh, 0.0f}),
            rotate(turn, Vec3{0.0f, 0.0f, -1.0f}),
            {0.5f - 0.5f * across, 0.5f - 0.5f * up}};
    };
    draft.add(Sheet{std::array{-1.0f, 1.0f}, std::array{-1.0f, 1.0f}, screen}, {Finish::SCREEN, pattern});
}

}  // namespace

InteriorPlan interiorOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    InteriorPlan plan;
    const float side = recipe.m_steersFromRight ? -1.0f : 1.0f;
    const float across = 0.42f * frame.m_halfWidth;
    const float floor = frame.floorHeight();
    const float belt = frame.m_waist.at(frame.m_doorSeams[1]);
    const float hips = std::max(floor + HIP_HEIGHT, std::min(belt - 0.36f, frame.m_roofHeight - 0.98f));
    const float along = std::max(frame.m_doorSeams[1] + 0.24f, frame.m_rearBase + 0.42f);
    plan.m_driver = {side * across, hips, along};
    plan.m_passenger = {-side * across, hips, along};
    plan.m_hasBackSeat = frame.m_doorsPerSide > 1;
    plan.m_backSeat = {0.0f, hips + 0.03f, std::max(frame.m_doorSeams[2] + 0.02f, frame.m_rearBase + 0.36f)};
    plan.m_column = normalize(Vec3{0.0f, std::sin(COLUMN_TILT), -std::cos(COLUMN_TILT)});
    const float dash = frame.m_cowl - DASH_DEPTH;
    plan.m_steeringWheel = {side * across, hips + 0.33f, std::min(along + 0.50f, dash - 0.06f)};
    return plan;
}

void addInterior(
    const VehicleRecipe& recipe,
    const VehicleFrame& frame,
    const Hull& hull,
    const ShapeDetail& detail,
    ShapeDraft& draft) {
    if (!detail.m_hasInterior) {
        return;
    }
    const InteriorPlan plan = interiorOf(recipe, frame);
    MeshDraft& body = draft[Part::BODY].m_solid;
    const std::size_t steps = detail.m_hasTrifles ? 2 : 1;
    const Dress cabinDress{Finish::CABIN};
    const float half = frame.m_halfWidth - SIDE_WALL;
    const float floor = frame.floorHeight();
    const float bulkhead = frame.m_cowl - 0.02f;
    const bool hasCargoRoom = frame.m_rear == RearKind::TAILGATE || frame.m_rear == RearKind::BARN_DOORS;
    const float cabinEnd = hasCargoRoom ? frame.m_hullTail + 0.14f : frame.m_rearBase + 0.03f;

    const auto addPlate =
        [&](const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& facing, Dress dress, float shade) {
            const std::array first{a, b};
            const std::array second{c, b + (c - a)};
            body.addStrip(first, second, facing, dress, shade);
        };
    const Vec3 up{0.0f, 1.0f, 0.0f};
    addPlate({-half, floor, bulkhead}, {half, floor, bulkhead}, {-half, floor, cabinEnd}, up, cabinDress, FLOOR_SHADE);
    std::array<Vec3, BULKHEAD_POINTS> low{};
    std::array<Vec3, BULKHEAD_POINTS> high{};
    for (std::size_t point = 0; point < BULKHEAD_POINTS; ++point) {
        const float across = std::lerp(-half, half, static_cast<float>(point) / (BULKHEAD_POINTS - 1));
        low[point] = {across, frame.m_sill, bulkhead};
        high[point] = {across, hull.cover(across, bulkhead).m_position.y - BULKHEAD_BELOW, bulkhead};
    }
    body.addStrip(low, high, {0.0f, 0.0f, 1.0f}, {Finish::UNDERBODY}, BAY_SHADE);
    body.addStrip(low, high, {0.0f, 0.0f, -1.0f}, cabinDress, BAY_SHADE);
    for (const float side : {-1.0f, 1.0f}) {
        const Vec3 foot{side * half, floor, bulkhead};
        const Vec3 behind{side * half, floor, frame.m_doorSeams[0] - FOOTWELL_OVERLAP};
        const Vec3 above{side * half, high.front().y, bulkhead};
        addPlate(foot, behind, above, {-side, 0.0f, 0.0f}, cabinDress, BAY_SHADE);
    }

    const float dashTop = frame.m_waist.at(frame.m_cowl - 0.3f) - DASH_BELOW;
    const Vec3 dash{0.0f, dashTop - 0.13f, frame.m_cowl - 0.5f * DASH_DEPTH - 0.02f};
    body.addBox(dash, {half - 0.01f, 0.13f, 0.5f * DASH_DEPTH}, 0.06f, steps, cabinDress, {}, 0.8f);
    const Vec3 binnacle{plan.m_driver.x, dashTop + 0.022f, dash.z - 0.5f * DASH_DEPTH + 0.09f};
    body.addBox(binnacle, {0.17f, 0.045f, 0.075f}, 0.035f, steps, cabinDress, {}, 0.8f);
    if (detail.m_hasTrifles) {
        const Quat lean = Quat::fromAxisAngle(X, 0.25f);
        addScreen(body, binnacle + Vec3{0.0f, -0.008f, -0.0775f}, lean, 0.135f, 0.040f, 0);
        const Vec3 centre{0.0f, dashTop - 0.015f, dash.z - 0.5f * DASH_DEPTH - 0.012f};
        body.addBox(centre + Vec3{0.0f, 0.0f, 0.008f}, {0.125f, 0.072f, 0.007f}, 0.006f, 1, {Finish::TRIM}, lean);
        addScreen(body, centre + rotate(lean, Vec3{0.0f, 0.0f, -0.001f}), lean, 0.115f, 0.062f, 1);
        const float consoleEnd = plan.m_driver.z - 0.12f;
        const float consoleStart = dash.z - 0.4f * DASH_DEPTH;
        body.addBox(
            {0.0f, floor + 0.15f, 0.5f * (consoleStart + consoleEnd)},
            {0.095f, 0.15f, 0.5f * (consoleStart - consoleEnd)},
            0.03f,
            2,
            cabinDress,
            {},
            0.6f);
        const Vec3 stick{0.0f, floor + 0.30f, plan.m_driver.z + 0.30f};
        body.addTube(std::array{stick, stick + Vec3{0.0f, 0.09f, -0.015f}}, 0.007f, 6, {Finish::STEEL});
        body.addBox(stick + Vec3{0.0f, 0.105f, -0.018f}, {0.020f, 0.022f, 0.020f}, 0.018f, 2, {Finish::TRIM});
    }

    const float seatHalf = std::min(0.255f, 0.29f * frame.m_halfWidth);
    addSeat(body, plan.m_driver, seatHalf, 0.36f, steps);
    addSeat(body, plan.m_passenger, seatHalf, 0.36f, steps);
    if (plan.m_hasBackSeat) {
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 hips = plan.m_backSeat + Vec3{side * 0.36f * frame.m_halfWidth, 0.0f, 0.0f};
            addSeat(body, hips, 0.33f * frame.m_halfWidth, 0.30f, steps);
        }
    }
    MeshDraft& wheel = draft[Part::STEERING_WHEEL].m_solid;
    addSteeringWheel(wheel, plan, detail.m_hasTrifles ? 28 : 14);
    body.addTube(
        std::array{plan.m_steeringWheel - plan.m_column * 0.02f, plan.m_steeringWheel - plan.m_column * 0.24f},
        0.032f,
        8,
        {Finish::TRIM});

    const float belt = frame.m_waist.at(frame.m_doorSeams[2]) - 0.03f;
    for (const float side : {-1.0f, 1.0f}) {
        const float seam = frame.m_doorSeams[2] + 0.01f;
        if (seam - cabinEnd > 0.02f) {
            const float wall =
                hasCargoRoom ? std::min(half, frame.lastAxle().m_across - 0.5f * frame.m_tyreWidth - 0.10f) : half;
            const float last = std::min(wall, hull.insideAt(cabinEnd) - 0.02f);
            addPlate(
                {side * wall, floor, seam},
                {side * last, floor, cabinEnd},
                {side * wall, belt, seam},
                {-side, 0.0f, 0.0f},
                cabinDress,
                0.5f);
        }
        const float post = frame.m_doorSeams[1];
        const Vec3 foot{side * (half + 0.005f), 0.5f * (floor + belt), post};
        body.addBox(foot, {0.030f, 0.5f * (belt - floor), 0.045f}, 0.01f, 1, {Finish::TRIM}, {}, 0.5f);
    }
    if (hasCargoRoom) {
        return;
    }
    const float backTop = belt - 0.02f;
    addPlate(
        {-half, floor, cabinEnd},
        {half, floor, cabinEnd},
        {-half, backTop, cabinEnd},
        {0.0f, 0.0f, 1.0f},
        cabinDress,
        0.5f);
    if (frame.m_rear != RearKind::BOOT) {
        return;
    }
    const float shelfFront = plan.m_hasBackSeat ? plan.m_backSeat.z - 0.36f : plan.m_driver.z - 0.45f;
    addPlate(
        {-half, backTop, shelfFront}, {half, backTop, shelfFront}, {-half, backTop, cabinEnd}, up, cabinDress, 0.8f);
    const float bootEnd = frame.m_hullTail + 0.10f;
    const float narrow = frame.lastAxle().m_across - 0.5f * frame.m_tyreWidth - 0.10f;
    const float bootFloor = floor + 0.06f;
    addPlate(
        {-narrow, bootFloor, cabinEnd},
        {narrow, bootFloor, cabinEnd},
        {-narrow, bootFloor, bootEnd},
        up,
        cabinDress,
        0.4f);
    const float narrowEnd = hull.insideAt(bootEnd) - 0.02f;
    addPlate(
        {-narrowEnd, bootFloor, bootEnd},
        {narrowEnd, bootFloor, bootEnd},
        {-narrowEnd, bootFloor + 0.30f, bootEnd},
        {0.0f, 0.0f, 1.0f},
        cabinDress,
        0.4f);
    addPlate(
        {-half, bootFloor, cabinEnd},
        {half, bootFloor, cabinEnd},
        {-half, backTop, cabinEnd},
        {0.0f, 0.0f, -1.0f},
        cabinDress,
        0.3f);
    for (const float side : {-1.0f, 1.0f}) {
        const float wall = std::min(narrow, narrowEnd);
        addPlate(
            {side * wall, bootFloor, cabinEnd},
            {side * wall, bootFloor, bootEnd},
            {side * wall, backTop - 0.06f, cabinEnd},
            {-side, 0.0f, 0.0f},
            cabinDress,
            0.4f);
    }
}

}  // namespace MakersDozen::Vehicles
