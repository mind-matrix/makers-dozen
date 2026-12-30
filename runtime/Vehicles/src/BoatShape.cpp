#include "BoatShape.h"

#include <utility>

#include "BoatBodies.h"
#include "BoatPlan.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
/// How far each of these turns from the middle, in radians.
constexpr float HELM_WIDEST = 5.5f;
constexpr float BARS_WIDEST = 0.62f;
constexpr float MOTOR_WIDEST = 0.55f;
constexpr float RUDDER_WIDEST = 0.70f;
constexpr float BOOM_WIDEST = 1.45f;
constexpr float JIB_WIDEST = 1.20f;
/// How much farther a steering wheel turns than the motor.
constexpr float HELM_RATIO = 9.0f;
/// How far ahead of the hinges of two rudders the bar between their tillers is.
constexpr float TILLER = 0.85f;
constexpr float PASSENGER_BEHIND = 0.45f;

bool hasOutboard(const VehicleRecipe& recipe) {
    return recipe.m_body == BodyStyle::INFLATABLE_BOAT ||
           (recipe.m_body == BodyStyle::MOTOR_BOAT && recipe.m_motor == BoatMotor::OUTBOARD);
}

RigPart turning(const Vec3& pivot, const Vec3& axis, float widest, Part carrier = Part::BODY) {
    return {.m_isThere = true, .m_pivot = pivot, .m_axis = axis, .m_widest = widest, .m_carrier = carrier};
}

/// What steers a boat with an engine, and what drives it.
void rigDrive(const VehicleRecipe& recipe, const BoatPlan& plan, VehicleRig& rig) {
    const Vec3& push = plan.m_frame.m_boat.m_push;
    const bool isJetSki = recipe.m_body == BodyStyle::JET_SKI;
    rig[Part::STEERING_WHEEL] = turning(plan.m_helm, plan.m_helmAxis, isJetSki ? BARS_WIDEST : HELM_WIDEST);
    rig.m_steeringRatio = isJetSki ? 1.0f : HELM_RATIO;
    if (isJetSki) {
        rig[Part::OUTBOARD] = turning({0.0f, push.y, plan.m_hull.sheer(0.0f).z}, UP, MOTOR_WIDEST);
        const Vec3 foot = plan.m_helm + Vec3{0.20f, -0.17f, 0.36f};
        rig[Part::MIRROR_LEFT] = {.m_isThere = true, .m_pivot = foot, .m_comesOff = true};
        rig[Part::MIRROR_RIGHT] = {.m_isThere = true, .m_pivot = mirrored(foot), .m_comesOff = true};
        return;
    }
    if (hasOutboard(recipe)) {
        const Vec3 hinge = plan.m_motor + Vec3{0.0f, 0.0f, -0.115f * plan.m_motorSize};
        rig[Part::OUTBOARD] = turning(hinge, UP, MOTOR_WIDEST);
        rig[Part::PROPELLER] =
            turning(plan.m_motor + Vec3{0.0f, -0.720f, -0.390f} * plan.m_motorSize, AHEAD, 0.0f, Part::OUTBOARD);
        return;
    }
    rig[Part::PROPELLER] = turning(push - UP * 0.10f, AHEAD, 0.0f);
    rig[Part::RUDDER] = turning(plan.m_frame.m_boat.m_rudder.m_middle, UP, MOTOR_WIDEST);
}

/// The sails of a boat, what holds them, and its rudders.
void rigSails(const BoatPlan& plan, VehicleRig& rig) {
    const float aside = plan.m_hull.aside();
    const RigPlan& sails = plan.m_rig;
    rig[Part::RUDDER] = turning(plan.m_rudder + LEFT * aside, plan.m_rudderAxis, RUDDER_WIDEST);
    if (aside > 0.0f) {
        rig[Part::RUDDER_RIGHT] = turning(plan.m_rudder - LEFT * aside, plan.m_rudderAxis, RUDDER_WIDEST);
        rig[Part::STEERING_WHEEL] = turning(plan.m_rudder + LEFT * aside + AHEAD * TILLER, plan.m_rudderAxis, 0.0f);
    }
    rig.m_steeringRatio = 1.0f;
    const Vec3 mast = normalize(sails.m_top - sails.m_foot);
    const float share = (sails.m_main.m_tack.y - sails.m_foot.y) / (sails.m_top.y - sails.m_foot.y);
    const Vec3 gooseneck = sails.m_foot + (sails.m_top - sails.m_foot) * share;
    rig[Part::BOOM] = turning(gooseneck, mast, BOOM_WIDEST);
    rig[Part::MAINSAIL] = turning(gooseneck, mast, 0.0f, Part::BOOM);
    rig[Part::JIB] = turning(sails.m_jib.m_tack, normalize(sails.m_jib.m_head - sails.m_jib.m_tack), JIB_WIDEST);
    rig[Part::MAINSHEET] = {.m_isThere = true, .m_pivot = sails.m_sheetFoot};
    rig.m_sheetHead = sails.m_sheetHead;
}

}  // namespace

void buildBoat(const VehicleRecipe& recipe, const ShapeDetail& detail, ShapeDraft& draft) {
    const BoatPlan plan = boatPlanOf(recipe);
    BoatDraft boat{recipe, plan, detail};
    switch (recipe.m_body) {
        case BodyStyle::ROWING_BOAT:
            addRowingBoat(boat);
            break;
        case BodyStyle::KAYAK:
            addKayak(boat);
            break;
        case BodyStyle::JET_SKI:
            addJetSki(boat);
            break;
        case BodyStyle::INFLATABLE_BOAT:
            addInflatableBoat(boat);
            break;
        case BodyStyle::SAILING_DINGHY:
            addSailingDinghy(boat);
            break;
        case BodyStyle::CATAMARAN:
            addCatamaran(boat);
            break;
        case BodyStyle::SAILING_YACHT:
            addSailingYacht(boat);
            break;
        default:
            addMotorBoat(boat);
            break;
    }
    draft = std::move(boat.m_parts);
}

VehicleRig boatRigOf(const VehicleRecipe& recipe) {
    const BoatPlan plan = boatPlanOf(recipe);
    const VehicleFrame& frame = plan.m_frame;
    const BoatMeasures& boat = frame.m_boat;
    VehicleRig rig;
    rig[Part::BODY].m_isThere = true;
    if (isSailed(recipe.m_body)) {
        rigSails(plan, rig);
    } else if (isRowed(recipe.m_body)) {
        const bool isKayak = recipe.m_body == BodyStyle::KAYAK;
        rig.m_stroke = isKayak ? StrokeKind::PADDLED : StrokeKind::ROWED;
        rig[Part::OAR_LEFT] = turning(plan.m_rowlock, UP, 0.0f);
        if (!isKayak) {
            rig[Part::OAR_RIGHT] = turning(mirrored(plan.m_rowlock), UP, 0.0f);
        }
    } else {
        rigDrive(recipe, plan, rig);
    }

    rig.m_driver = boat.m_crew;
    rig.m_passenger = boat.m_crew - Vec3{0.0f, 0.0f, PASSENGER_BEHIND};
    if (recipe.m_body == BodyStyle::MOTOR_BOAT || isSailed(recipe.m_body)) {
        rig.m_passenger = mirrored(boat.m_crew);
    }
    const Vec3 bow = plan.m_hull.sheer(0.96f);
    const Vec3 stern = plan.m_hull.sheer(0.0f);
    rig.m_headLamp = {0.05f, bow.y, bow.z};
    rig.m_tailLamp = {0.05f, stern.y, stern.z};
    const auto mount = [&](Mount place) -> Vec3& { return rig.m_mounts[static_cast<std::size_t>(place)]; };
    const Vec3 side = plan.m_hull.sheer(0.45f);
    mount(Mount::NOSE) = {0.0f, bow.y, frame.m_nose};
    mount(Mount::BONNET) = {0.0f, plan.m_hull.sheer(0.8f).y, plan.m_hull.sheer(0.8f).z};
    mount(Mount::ROOF) = {0.0f, frame.m_roofHeight, 0.0f};
    mount(Mount::BOOT) = {0.0f, stern.y, stern.z + 0.3f};
    mount(Mount::TAIL) = {0.0f, stern.y, frame.m_tail};
    mount(Mount::LEFT_SIDE) = side;
    mount(Mount::RIGHT_SIDE) = mirrored(side);
    return rig;
}

}  // namespace MakersDozen::Vehicles
