#include "MakersDozen/Vehicles/DriverPlace.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "AircraftPlan.h"
#include "BoatPlan.h"
#include "Cabin.h"
#include "Cutout.h"
#include "Fittings.h"
#include "Hull.h"
#include "InteriorPlan.h"
#include "Junk/Core/Quat.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleShape.h"

namespace MakersDozen::Vehicles {

namespace {

using Junk::Core::Quat;
using Junk::Core::Vec3;

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr float QUARTER_TURN = 0.5f * std::numbers::pi_v<float>;
constexpr float DEGREE = std::numbers::pi_v<float> / 180.0f;
constexpr std::array<float, 2> SIDES{1.0f, -1.0f};

/// How far above the level of its hub the hands hold a steering wheel, as an angle, and how thick its rim is.
constexpr float HANDS_UP = 20.0f * DEGREE;
constexpr float RIM = 0.015f;
/// Where the handle of a car's door is up its side, and how far behind the seam at the rear edge of the door and
/// outside of its skin.
constexpr float HANDLE_UP = 0.88f;
constexpr float HANDLE_FROM_SEAM = 0.17f;
constexpr float HANDLE_OUT = 0.034f;
/// Where a door is pulled shut from inside: how far inside of its skin and below the handle, and what share of the
/// way from the handle to the hinge.
constexpr float PULL_IN = 0.10f;
constexpr float PULL_BELOW = 0.06f;
constexpr float PULL_AHEAD = 0.25f;
/// How far from the hips the balls of the feet are at most, in metres.
constexpr float LEG_REACH = 1.0f;
/// How far ahead of the hand on a tiller the one who sits beside it is at most, in metres.
constexpr float FROM_TILLER = 0.36f;
/// Down to which share of its length a hand can slide on a tiller.
constexpr float SLIDES = 0.55f;
/// How far ahead of the hips the feet of someone are who sits on a bench, how much farther for each metre that the seat
/// is lower than `LOW_SEAT` above the floor, and how high above the soles the ankles are.
constexpr float FEET_AHEAD = 0.42f;
constexpr float STRETCHED = 1.6f;
constexpr float LOW_SEAT = 0.30f;
constexpr float ANKLE = 0.08f;
/// How long a thigh and a shin are.
constexpr float LEG_BONE = 0.44f;

Vec3 mirrored(const Vec3& place) {
    return place * Vec3{-1.0f, 1.0f, 1.0f};
}

/// A hand around a bar that points along `bar`, with its palm `out` of it, and the fingers pointing about to `ahead`.
HandHold around(Part part, const Vec3& place, float radius, const Vec3& bar, const Vec3& out, const Vec3& ahead) {
    const Vec3 axis = normalize(bar);
    const Vec3 palm = normalize(out - axis * dot(out, axis));
    Vec3 fingers = normalize(cross(axis, palm));
    if (dot(fingers, ahead) < 0.0f) {
        fingers = fingers * -1.0f;
    }
    return {.m_part = part, .m_place = place, .m_radius = radius, .m_out = palm, .m_fingers = fingers};
}

/// A hand that lies on something with its palm down.
HandHold lying(const Vec3& place, const Vec3& fingers) {
    return {.m_place = place, .m_radius = 0.0f, .m_out = UP, .m_fingers = normalize(fingers), .m_isFlat = true};
}

/// Both hands on a steering wheel with its hub at `middle`, whose column points to the driver along `column`.
std::array<HandHold, 2> onWheel(const Vec3& middle, const Vec3& column, float radius) {
    const Vec3 up = normalize(cross(column, LEFT)) * (cross(column, LEFT).y < 0.0f ? -1.0f : 1.0f);
    std::array<HandHold, 2> hands;
    for (std::size_t hand = 0; hand < SIDES.size(); ++hand) {
        const Vec3 out = LEFT * (SIDES[hand] * std::cos(HANDS_UP)) + up * std::sin(HANDS_UP);
        const Vec3 along = cross(column, out);
        hands[hand] =
            around(Part::STEERING_WHEEL, middle + out * radius, RIM, along, out + column * 0.8f, column * -1.0f);
    }
    return hands;
}

/// Both hands on handlebars whose left grip is at `grip` and points outwards along `bar`.
std::array<HandHold, 2> onBars(const Vec3& grip, float radius, const Vec3& bar) {
    const Vec3 out{0.0f, 0.85f, -0.55f};
    const HandHold left = around(Part::STEERING_WHEEL, grip, radius, bar, out, AHEAD);
    const HandHold right = around(Part::STEERING_WHEEL, mirrored(grip), radius, mirrored(bar), out, AHEAD);
    return {left, right};
}

/// Both feet at `left` and at the same place on the other side of the driver, whose middle is at `middle`.
std::array<FootHold, 2> bothFeet(const Vec3& left, const Vec3& toes, float middle = 0.0f) {
    const Vec3 right{2.0f * middle - left.x, left.y, left.z};
    return {
        FootHold{.m_place = left, .m_toes = normalize(toes)}, FootHold{.m_place = right, .m_toes = normalize(toes)}};
}

/// Brings `place` back along the vehicle until legs reach there from `hips`.
Vec3 inReach(const Vec3& hips, const Vec3& place) {
    const Vec3 way = place - hips;
    const float ahead = std::sqrt(std::max(LEG_REACH * LEG_REACH - way.x * way.x - way.y * way.y, 0.0f));
    return {place.x, place.y, hips.z + std::min(way.z, ahead)};
}

DriverPlace inCar(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    const InteriorPlan plan = interiorOf(recipe, frame);
    const Hull hull(frame);
    const Cabin cabin(frame, hull);
    const BodySeams seams = BodySeams::of(frame, hull, cabin);
    const float pedals = std::min(plan.m_bulkhead - 0.10f, plan.m_driver.z + 0.95f);
    const float behindSeam = hull.wall(seams.m_doorMiddle.at(HANDLE_UP), HANDLE_UP).m_position.z + HANDLE_FROM_SEAM;
    const SheetPoint skin = hull.wall(hull.aroundAt(behindSeam), HANDLE_UP);
    const Vec3 handle = skin.m_position + skin.m_normal * HANDLE_OUT;
    const float hinge = hull.wall(seams.m_doorStart.at(0.6f), 0.6f).m_position.z;
    const Vec3 pull{handle.x - HANDLE_OUT - PULL_IN, handle.y - PULL_BELOW, std::lerp(handle.z, hinge, PULL_AHEAD)};
    const bool isLeft = plan.m_side > 0.0f;
    const Vec3 foot = plan.m_driver + Vec3{0.0f, plan.m_floor - plan.m_driver.y, 0.0f};
    return {
        .m_posture = Posture::CHAIR,
        .m_hips = plan.m_driver,
        .m_lean = plan.m_frontLean,
        .m_hands = onWheel(plan.m_steeringWheel, plan.m_column, plan.m_wheelRadius),
        .m_feet =
            {FootHold{
                 .m_place = inReach(plan.m_driver, foot + Vec3{0.14f, 0.05f, pedals - plan.m_driver.z - 0.07f}),
                 .m_toes = normalize(Vec3{0.05f, 0.55f, 1.0f})},
             FootHold{
                 .m_place = inReach(plan.m_driver, foot + Vec3{-0.12f, 0.085f, pedals - plan.m_driver.z - 0.035f}),
                 .m_toes = normalize(Vec3{-0.05f, 0.75f, 1.0f})}},
        .m_wayIn = WayIn::DOOR,
        .m_side = plan.m_side,
        .m_door = isLeft ? Part::DOOR_FRONT_LEFT : Part::DOOR_FRONT_RIGHT,
        .m_handle = isLeft ? handle : mirrored(handle),
        .m_pull = isLeft ? pull : mirrored(pull),
        .m_doorTop = frame.m_roofHeight - 0.09f,
        .m_hinge = hinge,
        .m_floor = plan.m_floor,
        .m_sill = frame.m_sill + 0.14f,
        .m_edge = frame.halfWidthAt(plan.m_driver.z)};
}

DriverPlace onCycle(const VehicleRecipe& recipe, const VehicleFrame& frame, const VehicleRig& rig) {
    const CycleMeasures& cycle = frame.m_cycle;
    DriverPlace place{
        .m_posture = Posture::SADDLE,
        .m_hips = rig.m_driver,
        .m_hands = onBars(cycle.m_grip, 0.017f, LEFT + AHEAD * -0.15f),
        .m_feet = bothFeet(cycle.m_peg, {0.06f, -0.10f, 1.0f}),
        .m_wayIn = WayIn::OVER_SADDLE,
        .m_floor = cycle.m_peg.y,
        .m_sill = cycle.m_saddle.y,
        .m_edge = std::max(cycle.m_halfBody, frame.hasWheel(0, false) ? frame.m_halfWidth : 0.0f)};
    if (recipe.m_body == BodyStyle::SCOOTER) {
        place.m_feet = bothFeet({0.11f, cycle.m_peg.y, cycle.m_peg.z}, AHEAD);
        place.m_isStepThrough = true;
    }
    if (recipe.m_body == BodyStyle::BICYCLE) {
        constexpr float CRANK = 0.170f;
        constexpr float ACROSS = 0.125f;
        constexpr float THICK = 0.012f;
        const Vec3 along = rotate(Quat::fromAxisAngle(LEFT, 0.5f), UP) * CRANK;
        const Vec3& hub = cycle.m_rearHinge;
        place.m_feet = {
            FootHold{.m_part = Part::CRANKS, .m_place = hub + LEFT * ACROSS + along + UP * THICK},
            FootHold{.m_part = Part::CRANKS, .m_place = hub - LEFT * ACROSS - along + UP * THICK}};
    }
    return place;
}

/// Someone who sits at the left side of a boat, looks across it and steers with the tiller of its rudder.
void sitAtTiller(DriverPlace& place, Part part, const Vec3& tiller, const Vec3& bar) {
    const Vec3 across = LEFT * -1.0f;
    place.m_posture = Posture::BENCH;
    place.m_heading = -QUARTER_TURN;
    place.m_hips.z = std::min(place.m_hips.z, tiller.z + FROM_TILLER);
    const float above = place.m_hips.y - place.m_floor;
    const float reach = FEET_AHEAD + STRETCHED * std::max(LOW_SEAT - above, 0.0f);
    const float drop = above - ANKLE;
    const float far = std::hypot(reach, drop);
    const float raised = std::sqrt(std::max(LEG_BONE * LEG_BONE - 0.25f * far * far, 0.0f)) / far;
    const Vec3 thigh = across * (0.5f * reach + raised * drop) + UP * (raised * reach - 0.5f * drop);
    const Vec3 knee = place.m_hips + thigh * 0.85f + UP * 0.05f + AHEAD * 0.10f;
    place.m_hands = {lying(knee, across + AHEAD * -0.2f), around(part, tiller, 0.014f, bar, UP, across)};
    const Vec3 foot{place.m_hips.x - reach, place.m_floor, place.m_hips.z};
    place.m_feet = {
        FootHold{.m_place = foot + AHEAD * 0.13f, .m_toes = across},
        FootHold{.m_place = foot - AHEAD * 0.11f, .m_toes = across}};
}

DriverPlace inBoat(const VehicleRecipe& recipe, const VehicleRig& rig) {
    const BoatPlan plan = boatPlanOf(recipe);
    const VehicleFrame& frame = plan.m_frame;
    const Vec3& hips = rig.m_driver;
    const float share = plan.m_hull.shareAt(hips.z);
    DriverPlace place{
        .m_posture = Posture::BENCH,
        .m_hips = hips,
        .m_wayIn = WayIn::OVER_SIDE,
        .m_floor = plan.m_floor,
        .m_sill = plan.m_hull.sheer(share).y,
        .m_edge = plan.m_hull.sheer(share).x + plan.m_hull.aside()};
    const Vec3 toGrip{0.0f, 0.10f, 0.0f};
    switch (recipe.m_body) {
        case BodyStyle::ROWING_BOAT: {
            const float inboard = std::min(0.29f * plan.m_oarLength, plan.m_rowlock.x - 0.05f);
            const float lean =
                std::asin(std::clamp((plan.m_rowlock.y - 0.10f) / (plan.m_oarLength - inboard - 0.35f), 0.0f, 0.5f));
            const Vec3 out{std::cos(lean), -std::sin(lean), 0.0f};
            const Vec3 grip = plan.m_rowlock - out * (inboard - 0.07f);
            const Vec3 astern = AHEAD * -1.0f;
            place.m_heading = 2.0f * QUARTER_TURN;
            place.m_hands = {
                around(Part::OAR_RIGHT, mirrored(grip), 0.016f, mirrored(out), UP + AHEAD * 0.5f, astern),
                around(Part::OAR_LEFT, grip, 0.016f, out, UP + AHEAD * 0.5f, astern)};
            const FootHold brace{
                .m_place = {-0.13f, plan.m_floor + 0.07f, hips.z - 0.70f}, .m_toes = {0.0f, 0.6f, -0.8f}};
            place.m_feet = {brace, FootHold{.m_place = mirrored(brace.m_place), .m_toes = brace.m_toes}};
            break;
        }
        case BodyStyle::KAYAK: {
            constexpr float APART = 0.33f;
            place.m_posture = Posture::FLOOR;
            place.m_lean = 0.08f;
            for (std::size_t hand = 0; hand < SIDES.size(); ++hand) {
                place.m_hands[hand] = around(
                    Part::OAR_LEFT,
                    plan.m_rowlock + LEFT * (SIDES[hand] * APART),
                    0.015f,
                    LEFT,
                    UP + AHEAD * -0.6f,
                    AHEAD);
                place.m_hands[hand].m_slides = LEFT * (-0.75f * SIDES[hand] * APART);
            }
            place.m_feet = bothFeet({0.11f, hips.y + 0.02f, hips.z + 0.98f}, {0.12f, 0.9f, 0.45f});
            break;
        }
        case BodyStyle::JET_SKI: {
            const Vec3 ahead = normalize(cross(LEFT, plan.m_helmAxis));
            const Vec3 grip = plan.m_helm + LEFT * 0.315f + plan.m_helmAxis * 0.046f - ahead * 0.057f;
            place.m_posture = Posture::SADDLE;
            place.m_hands = onBars(grip, 0.0175f, LEFT + ahead * -0.35f);
            place.m_feet = bothFeet({0.27f, plan.m_floor, hips.z + 0.22f}, {0.05f, 0.0f, 1.0f});
            break;
        }
        case BodyStyle::INFLATABLE_BOAT:
        case BodyStyle::MOTOR_BOAT: {
            const bool isInflatable = recipe.m_body == BodyStyle::INFLATABLE_BOAT;
            place.m_posture = isInflatable ? Posture::BENCH : Posture::CHAIR;
            place.m_lean = isInflatable ? 0.0f : 0.18f;
            place.m_hands = onWheel(plan.m_helm, plan.m_helmAxis, isInflatable ? 0.165f : 0.175f);
            place.m_feet = bothFeet({hips.x + 0.13f, plan.m_floor, hips.z + 0.42f}, {0.05f, 0.0f, 1.0f}, hips.x);
            break;
        }
        default: {
            const bool isPair = plan.m_hull.aside() > 0.0f;
            const float reach = recipe.m_body == BodyStyle::CATAMARAN       ? 0.85f
                                : recipe.m_body == BodyStyle::SAILING_YACHT ? 1.05f
                                                                            : 0.95f;
            const Vec3 end = plan.m_rudder + toGrip + AHEAD * reach;
            if (isPair) {
                const float aside = std::min(hips.x - 0.45f, plan.m_hull.aside());
                sitAtTiller(place, Part::STEERING_WHEEL, end + LEFT * aside, LEFT);
                place.m_hands[1] = around(Part::STEERING_WHEEL, end + LEFT * aside, 0.014f, LEFT, UP, AHEAD * -1.0f);
                place.m_hands[1].m_slides = LEFT * (0.9f * (plan.m_hull.aside() - aside));
            } else {
                const Vec3 tiller = AHEAD * reach + UP * 0.08f;
                sitAtTiller(place, Part::RUDDER, end - AHEAD * 0.06f - UP * 0.006f, tiller);
                place.m_hands[1].m_slides = tiller * -SLIDES;
            }
            break;
        }
    }
    place.m_edge = std::max(place.m_edge, frame.m_halfWidth);
    return place;
}

/// The rear edge of `door`, and the middle between its lower and its upper one.
Corner rearMiddleOf(const DoorPlan& door) {
    const auto [rear, front] = std::ranges::minmax(door.m_outline, {}, &Corner::m_along);
    const auto [low, high] = std::ranges::minmax(door.m_outline, {}, &Corner::m_up);
    return {.m_along = rear.m_along, .m_up = 0.5f * (low.m_up + high.m_up)};
}

DriverPlace inAircraft(const VehicleRecipe& recipe) {
    const AircraftPlan plan = aircraftPlanOf(recipe);
    const Vec3& hips = plan.m_pilot;
    const bool isLeft = hips.x >= 0.0f;
    const float side = isLeft ? 1.0f : -1.0f;
    const bool isAlone = plan.m_canopy.has_value();
    DriverPlace place{
        .m_posture = Posture::CHAIR,
        .m_hips = hips,
        .m_lean = isAlone ? 0.30f : 0.20f,
        .m_feet = bothFeet({hips.x + 0.10f, plan.m_floor + 0.09f, hips.z + 0.80f}, {0.0f, 0.65f, 1.0f}, hips.x),
        .m_wayIn = WayIn::LADDER,
        .m_side = side,
        .m_floor = plan.m_floor,
        .m_sill = plan.m_floor,
        .m_edge = plan.m_frame.m_halfWidth,
        .m_isSeen = isAlone || isHelicopter(recipe.m_body) || recipe.m_body == BodyStyle::FLOATPLANE};
    const Vec3 stick = hips + Vec3{0.0f, (isAlone ? 0.10f : 0.16f) - 0.055f, 0.395f};
    const HandHold onStick = around(Part::BODY, stick, 0.018f, UP, LEFT * -1.0f + AHEAD * -0.4f, AHEAD);
    if (isHelicopter(recipe.m_body)) {
        const Vec3 rod{0.0f, 0.20f, 0.46f};
        const Vec3 lever = Vec3{hips.x + 0.29f, plan.m_floor + 0.14f, hips.z - 0.10f} + rod * 0.90f;
        place.m_hands = {around(Part::BODY, lever, 0.018f, rod, LEFT + UP * 0.8f, LEFT * -1.0f), onStick};
    } else if (isAlone) {
        place.m_hands = {lying(hips + Vec3{0.30f, 0.05f, 0.42f}, AHEAD), onStick};
    } else {
        const HandHold left = around(Part::BODY, stick, 0.018f, UP, LEFT + AHEAD * -0.4f, AHEAD);
        const HandHold onThrottle = lying({0.05f * side, plan.m_floor + 0.40f, hips.z + 0.42f}, AHEAD);
        place.m_hands = isLeft ? std::array{left, onThrottle} : std::array{onThrottle, onStick};
    }
    const auto door = std::ranges::find(plan.m_doors, Part::DOOR_FRONT_LEFT, &DoorPlan::m_part);
    const bool hasDoor = door != plan.m_doors.end() && door->m_isPair && door->m_slide == Vec3{};
    if (hasDoor) {
        constexpr float FROM_EDGE = 0.09f;
        const Corner rear = rearMiddleOf(*door);
        const float around = rear.m_up / plan.m_fuselage.girth();
        const Vec3 handle = plan.m_fuselage.at(around, rear.m_along + FROM_EDGE);
        const Vec3 pull = plan.m_fuselage.at(around, std::lerp(rear.m_along, door->m_pivot.z, PULL_AHEAD));
        const auto onSide = [&](const Vec3& at) { return isLeft ? at : mirrored(at); };
        place.m_wayIn = WayIn::DOOR;
        place.m_door = isLeft ? Part::DOOR_FRONT_LEFT : Part::DOOR_FRONT_RIGHT;
        place.m_handle = onSide(handle + LEFT * 0.02f);
        place.m_pull = onSide(pull - LEFT * 0.05f);
        const float top = std::ranges::max(door->m_outline, {}, &Corner::m_up).m_up;
        place.m_doorTop = plan.m_fuselage.at(top / plan.m_fuselage.girth(), hips.z).y;
        place.m_hinge = door->m_pivot.z;
        place.m_edge = handle.x;
    }
    return place;
}

}  // namespace

DriverPlace driverPlaceOf(const VehicleRecipe& recipe) {
    if (isAircraft(recipe.m_body)) {
        return inAircraft(recipe);
    }
    if (isBoat(recipe.m_body)) {
        return inBoat(recipe, rigOf(recipe));
    }
    const VehicleFrame frame = frameOf(recipe);
    return isCycle(recipe.m_body) ? onCycle(recipe, frame, rigOf(recipe)) : inCar(recipe, frame);
}

}  // namespace MakersDozen::Vehicles
