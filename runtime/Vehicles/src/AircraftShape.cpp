#include "AircraftShape.h"

#include <array>
#include <cstddef>
#include <initializer_list>
#include <utility>

#include "AircraftBodies.h"
#include "AircraftParts.h"
#include "AircraftPlan.h"
#include "SmallParts.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
/// How far each of these turns, in radians.
constexpr float AILERON_WIDEST = 0.38f;
constexpr float FLAP_WIDEST = 0.62f;
constexpr float ELEVATOR_WIDEST = 0.42f;
constexpr float RUDDER_WIDEST = 0.45f;
constexpr float CANOPY_WIDEST = 0.72f;

/// Fixes `part` and the one at the right that is its mirror image. A positive angle turns both the same way, or for
/// what `opensOutwards` each to its own side.
void fixPair(VehicleRig& rig, Part part, const RigPart& left, bool opensOutwards) {
    rig[part] = left;
    RigPart& right = rig[rightOf(part)];
    right = left;
    right.m_pivot = mirrored(left.m_pivot);
    right.m_slide = mirrored(left.m_slide);
    right.m_carrier = rightOf(left.m_carrier);
    const Vec3& axis = left.m_axis;
    right.m_axis = opensOutwards ? Vec3{axis.x, -axis.y, -axis.z} : Vec3{-axis.x, axis.y, axis.z};
}

/// The hinge of a flap, about which a positive angle lowers the trailing edge.
RigPart hanging(const Wing& wing, const Flap& flap, float widest, Part carrier) {
    const Hinge hinge = hingeOf(wing, flap);
    return {
        .m_isThere = true,
        .m_pivot = hinge.m_pivot,
        .m_axis = hinge.m_axis * (hinge.m_axis.x < 0.0f || hinge.m_axis.y < -0.5f ? 1.0f : -1.0f),
        .m_widest = widest,
        .m_comesOff = false,
        .m_carrier = carrier};
}

void rigWings(const AircraftPlan& plan, VehicleRig& rig) {
    const Wing& wing = *plan.m_wing;
    fixPair(rig, Part::WING_LEFT, {.m_isThere = true, .m_pivot = wing.middleAt(0.0f, 0.4f), .m_comesOff = true}, true);
    for (const Part part : {Part::AILERON_LEFT, Part::FLAP_LEFT}) {
        const Flap* inner = nullptr;
        for (const Flap& flap : plan.m_wingFlaps) {
            if (flap.m_part == part && inner == nullptr) {
                inner = &flap;
                const float widest = part == Part::AILERON_LEFT ? AILERON_WIDEST : FLAP_WIDEST;
                fixPair(rig, part, hanging(wing, flap, widest, Part::WING_LEFT), true);
            }
        }
    }
}

void rigTail(const AircraftPlan& plan, VehicleRig& rig) {
    rig[Part::TAIL] = {.m_isThere = true, .m_pivot = plan.m_fin.middleAt(0.0f, 0.4f), .m_comesOff = true};
    fixPair(rig, Part::ELEVATOR_LEFT, hanging(plan.m_tailplane, plan.m_elevator, ELEVATOR_WIDEST, Part::TAIL), true);
    const Hinge hinge = hingeOf(plan.m_fin, plan.m_rudder);
    const RigPart rudder{
        .m_isThere = true,
        .m_pivot = hinge.m_pivot,
        .m_axis = hinge.m_axis,
        .m_widest = RUDDER_WIDEST,
        .m_carrier = Part::TAIL};
    if (plan.m_hasTwoFins) {
        fixPair(rig, Part::RUDDER, rudder, false);
    } else {
        rig[Part::RUDDER] = rudder;
    }
}

void rigUndercarriage(const VehicleRecipe& recipe, const AircraftPlan& plan, VehicleRig& rig) {
    if (plan.m_frame.m_axleCount == 0 || isHelicopter(recipe.m_body)) {
        return;
    }
    const auto folding = [](const GearLeg& leg) {
        return RigPart{
            .m_isThere = true, .m_pivot = leg.m_hinge, .m_axis = normalize(leg.m_axis), .m_widest = leg.m_fold};
    };
    rig[Part::GEAR_FRONT] = folding(plan.m_frontLeg);
    fixPair(rig, Part::GEAR_DOOR_LEFT, folding(plan.m_frontBay.door()), true);
    RigPart main = folding(plan.m_mainLeg);
    if (recipe.m_body == BodyStyle::REGIONAL_AIRLINER) {
        main.m_carrier = Part::WING_LEFT;
    }
    fixPair(rig, Part::GEAR_LEFT, main, true);
}

void rigBlades(const VehicleRecipe& recipe, const AircraftPlan& plan, VehicleRig& rig) {
    const AircraftMeasures& aircraft = plan.m_frame.m_aircraft;
    if (isHelicopter(recipe.m_body)) {
        rig[Part::ROTOR] = {.m_isThere = true, .m_pivot = aircraft.m_rotor, .m_axis = UP};
        rig[Part::ROTOR_BLADES] = {
            .m_isThere = true, .m_pivot = aircraft.m_rotor, .m_axis = UP, .m_comesOff = true, .m_carrier = Part::ROTOR};
        rig[Part::TAIL_ROTOR] = {
            .m_isThere = true,
            .m_pivot = aircraft.m_tailRotor,
            .m_axis = LEFT,
            .m_comesOff = recipe.m_tailRotor == TailRotor::OPEN,
            .m_carrier = Part::TAIL};
    } else if (aircraft.m_propellerRadius > 0.0f) {
        const bool isSingle = recipe.m_body == BodyStyle::FLOATPLANE;
        const RigPart left{
            .m_isThere = true,
            .m_pivot = aircraft.m_thrust,
            .m_axis = AHEAD,
            .m_comesOff = true,
            .m_carrier = isSingle ? Part::BODY : Part::WING_LEFT};
        rig[Part::PROPELLER] = left;
        if (!isSingle) {
            fixPair(rig, Part::PROPELLER, left, false);
            rig[Part::PROPELLER_RIGHT].m_axis = AHEAD;
        }
    }
}

void rigDoors(const AircraftPlan& plan, VehicleRig& rig) {
    for (const DoorPlan& door : plan.m_doors) {
        const RigPart left{
            .m_isThere = true,
            .m_pivot = door.m_pivot,
            .m_axis = door.m_axis,
            .m_widest = door.m_widest,
            .m_comesOff = true,
            .m_slide = door.m_slide};
        if (door.m_isPair) {
            fixPair(rig, door.m_part, left, true);
        } else {
            rig[door.m_part] = left;
        }
    }
}

}  // namespace

void buildAircraft(const VehicleRecipe& recipe, const ShapeDetail& detail, ShapeDraft& draft, WheelDrafts& wheels) {
    const AircraftPlan plan = aircraftPlanOf(recipe);
    AircraftDraft aircraft{recipe, plan, detail};
    switch (recipe.m_body) {
        case BodyStyle::LIGHT_HELICOPTER:
            addLightHelicopter(aircraft);
            break;
        case BodyStyle::TRANSPORT_HELICOPTER:
            addTransportHelicopter(aircraft);
            break;
        case BodyStyle::AIRLINER:
            addAirliner(aircraft);
            break;
        case BodyStyle::REGIONAL_AIRLINER:
            addRegionalAirliner(aircraft);
            break;
        case BodyStyle::FIGHTER:
            addFighter(aircraft);
            break;
        case BodyStyle::FLOATPLANE:
            addFloatplane(aircraft);
            break;
        case BodyStyle::FLYING_BOAT:
            addFlyingBoat(aircraft);
            break;
        default:
            addTwinFighter(aircraft);
            break;
    }
    draft = std::move(aircraft.m_parts);
    if (plan.m_frame.m_axleCount > 0) {
        wheels.m_wheel = aircraftWheelOf(plan.m_frame.frontAxle(), plan.m_frontLeg, detail);
        wheels.m_rearWheel = aircraftWheelOf(plan.m_frame.lastAxle(), plan.m_mainLeg, detail);
    }
}

VehicleRig aircraftRigOf(const VehicleRecipe& recipe) {
    const AircraftPlan plan = aircraftPlanOf(recipe);
    const VehicleFrame& frame = plan.m_frame;
    VehicleRig rig;
    rig[Part::BODY].m_isThere = true;
    if (plan.m_wing.has_value()) {
        rigWings(plan, rig);
        rigTail(plan, rig);
    } else {
        rig[Part::TAIL] = {.m_isThere = true, .m_pivot = plan.m_fin.middleAt(0.0f, 0.5f), .m_comesOff = true};
    }
    rigUndercarriage(recipe, plan, rig);
    rigBlades(recipe, plan, rig);
    rigDoors(plan, rig);
    if (plan.m_canopy.has_value()) {
        rig[Part::CANOPY] = {
            .m_isThere = true,
            .m_pivot = plan.m_canopy->m_hinge,
            .m_axis = -LEFT,
            .m_widest = CANOPY_WIDEST,
            .m_comesOff = true};
    }

    rig.m_driver = plan.m_pilot;
    rig.m_passenger = plan.m_passenger;
    const FuselageLines& lines = plan.m_fuselage.lines();
    const float middle = 0.5f * (frame.m_nose + frame.m_hullTail);
    rig.m_headLamp = {0.05f, lines.m_nose.m_height, frame.m_nose};
    rig.m_tailLamp = {0.05f, lines.m_tail.m_height, frame.m_hullTail};
    if (isFighter(recipe.m_body)) {
        rig.m_exhausts[0] = plan.m_engine;
        rig.m_exhausts[1] = mirrored(plan.m_engine);
        rig.m_exhaustCount = plan.m_engine.x > 0.0f ? 2 : 1;
    }
    const auto mount = [&](Mount place) -> Vec3& { return rig.m_mounts[static_cast<std::size_t>(place)]; };
    const float ahead = 0.5f * (middle + frame.m_nose);
    const Vec3 side{lines.m_halfWidth.at(middle), lines.m_waist.at(middle), middle};
    mount(Mount::NOSE) = {0.0f, lines.m_nose.m_height, frame.m_nose};
    mount(Mount::BONNET) = plan.m_fuselage.at(0.25f, ahead);
    mount(Mount::ROOF) = plan.m_fuselage.at(0.25f, middle);
    mount(Mount::BOOT) = plan.m_fuselage.at(0.25f, 0.5f * (middle + frame.m_hullTail));
    mount(Mount::TAIL) = {0.0f, lines.m_tail.m_height, frame.m_hullTail};
    mount(Mount::LEFT_SIDE) = side;
    mount(Mount::RIGHT_SIDE) = mirrored(side);
    return rig;
}

}  // namespace MakersDozen::Vehicles
