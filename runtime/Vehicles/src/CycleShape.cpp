#include "CycleShape.h"

#include <numbers>
#include <utility>

#include "CycleBodies.h"
#include "CycleFrame.h"
#include "CyclePlan.h"
#include "CycleWheels.h"
#include "WheelBuilder.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// How far the lid beneath a saddle opens, and how far handlebars turn from the middle.
constexpr float SADDLE_WIDEST = 1.05f;
constexpr float BARS_WIDEST = 0.75f;
/// How far the hips of a rider are above the saddle.
constexpr float HIPS = 0.09f;
constexpr float PILLION = 0.34f;

}  // namespace

void buildCycle(const VehicleRecipe& recipe, const ShapeDetail& detail, ShapeDraft& draft, WheelDrafts& wheels) {
    const VehicleFrame frame = cycleFrameOf(recipe);
    const CyclePlan plan = cyclePlanOf(recipe, frame);
    CycleDraft cycle{recipe, frame, detail, CycleSpace(frame)};
    switch (recipe.m_body) {
        case BodyStyle::SCOOTER:
            addScooter(cycle, plan);
            break;
        case BodyStyle::RACING_BIKE:
            addRacingBike(cycle, plan);
            break;
        case BodyStyle::DIRT_BIKE:
            addDirtBike(cycle, plan);
            break;
        case BodyStyle::QUAD_BIKE:
            addQuadBike(cycle, plan);
            break;
        default:
            addBicycle(cycle, plan);
            break;
    }
    const bool isQuad = recipe.m_body == BodyStyle::QUAD_BIKE;
    wheels.m_wheel = isQuad ? quadWheelOf(cycle, true) : cycleWheelOf(cycle, true);
    wheels.m_rearWheel = isQuad ? quadWheelOf(cycle, false) : cycleWheelOf(cycle, false);
    cycle.m_frontHub.place({}, frame.wheelMiddle(0, true) * -1.0f);
    cycle.m_rearHub.place({}, frame.wheelMiddle(1, true) * -1.0f);
    wheels.m_hub = std::move(cycle.m_frontHub);
    wheels.m_rearHub = std::move(cycle.m_rearHub);
    draft = std::move(cycle.m_parts);
}

VehicleRig cycleRigOf(const VehicleRecipe& recipe) {
    const VehicleFrame frame = cycleFrameOf(recipe);
    const CyclePlan plan = cyclePlanOf(recipe, frame);
    const CycleMeasures& cycle = frame.m_cycle;
    const CycleSpace space(frame);
    const bool isQuad = recipe.m_body == BodyStyle::QUAD_BIKE;
    VehicleRig rig;
    rig[Part::BODY].m_isThere = true;
    rig[Part::STEERING_WHEEL] = {true, cycle.m_head, cycle.m_headAxis, BARS_WIDEST, false};
    rig.m_steeringRatio = 1.0f;
    if (recipe.m_body == BodyStyle::SCOOTER) {
        rig[Part::BOOT] = {true, space.onBody({0.0f, 0.715f, -0.110f}), {1.0f, 0.0f, 0.0f}, SADDLE_WIDEST, false};
    }
    if (recipe.m_body == BodyStyle::BICYCLE) {
        rig[Part::CRANKS] = {.m_isThere = true, .m_pivot = cycle.m_rearHinge, .m_axis = {1.0f, 0.0f, 0.0f}};
    }
    if (isQuad && recipe.m_frontBumper != Bumper::PAINTED) {
        rig[Part::BUMPER_FRONT] = {
            .m_isThere = true, .m_pivot = space.onBody({0.0f, 0.500f, 0.980f}), .m_comesOff = true};
    }
    if (plan.m_hasPlate) {
        rig[Part::BUMPER_REAR] = {.m_isThere = true, .m_pivot = plan.m_plateFoot, .m_comesOff = true};
    }
    if (plan.m_hasMirrors) {
        const Part carrier = plan.m_mirrorsSteer ? Part::STEERING_WHEEL : Part::BODY;
        rig[Part::MIRROR_LEFT] = {
            .m_isThere = true, .m_pivot = plan.m_mirrorFoot, .m_comesOff = true, .m_carrier = carrier};
        rig[Part::MIRROR_RIGHT] = {
            .m_isThere = true, .m_pivot = mirrored(plan.m_mirrorFoot), .m_comesOff = true, .m_carrier = carrier};
    }
    rig.m_hubs = {
        HubRig{isQuad ? HubKind::ARM : HubKind::FORK, cycle.m_frontHinge}, HubRig{HubKind::ARM, cycle.m_rearHinge}};

    rig.m_driver = cycle.m_saddle + Vec3{0.0f, HIPS, 0.0f};
    rig.m_passenger = rig.m_driver - Vec3{0.0f, 0.0f, PILLION};
    rig.m_exhaustCount = plan.m_silencers;
    rig.m_exhausts[0] = plan.m_silencerEnd;
    rig.m_exhausts[1] = mirrored(plan.m_silencerEnd);
    rig.m_headLamp = plan.m_headLamp;
    rig.m_tailLamp = plan.m_tailLamp;

    const auto mount = [&](Mount place) -> Vec3& { return rig.m_mounts[static_cast<std::size_t>(place)]; };
    mount(Mount::NOSE) = {0.0f, frame.frontAxle().m_wheelRadius, frame.m_nose};
    mount(Mount::BONNET) = space.onBody({0.0f, 0.0f, 0.10f}) + Vec3{0.0f, cycle.m_saddle.y + 0.13f, 0.0f};
    mount(Mount::ROOF) = {0.0f, frame.m_roofHeight, cycle.m_head.z};
    mount(Mount::BOOT) = cycle.m_saddle + Vec3{0.0f, 0.08f, -PILLION - 0.05f};
    mount(Mount::TAIL) = {0.0f, 0.5f * cycle.m_saddle.y, frame.m_tail};
    mount(Mount::LEFT_SIDE) = {cycle.m_halfBody, 0.5f * (cycle.m_saddle.y + frame.m_sill), cycle.m_saddle.z};
    mount(Mount::RIGHT_SIDE) = mirrored(mount(Mount::LEFT_SIDE));
    return rig;
}

}  // namespace MakersDozen::Vehicles
