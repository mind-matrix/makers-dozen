#include "MakersDozen/Vehicles/VehicleShape.h"

#include <algorithm>
#include <numbers>

#include "AircraftShape.h"
#include "BoatShape.h"
#include "BodyShell.h"
#include "Cabin.h"
#include "CargoBody.h"
#include "CycleShape.h"
#include "EngineBay.h"
#include "Fittings.h"
#include "Hull.h"
#include "Interior.h"
#include "InteriorPlan.h"
#include "WheelBuilder.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr std::array<ShapeDetail, LEVEL_COUNT> DETAILS{{
    {},
    {.m_cell = 0.11f, .m_longest = 0.60f, .m_hasTrifles = false, .m_edgeSteps = 2, .m_wheelSegments = 20},
    {.m_cell = 0.24f,
     .m_longest = 0.90f,
     .m_hasGaps = false,
     .m_hasInterior = false,
     .m_hasMarks = false,
     .m_hasTrifles = false,
     .m_edgeSteps = 2,
     .m_wheelSegments = 14},
    {.m_cell = 0.40f,
     .m_longest = 0.0f,
     .m_hasGaps = false,
     .m_hasInterior = false,
     .m_hasMarks = false,
     .m_hasTrifles = false,
     .m_isFar = true,
     .m_edgeSteps = 1,
     .m_wheelSegments = 12},
    {.m_cell = 0.80f,
     .m_longest = 0.0f,
     .m_hasGaps = false,
     .m_hasInterior = false,
     .m_hasMarks = false,
     .m_hasTrifles = false,
     .m_hasRods = false,
     .m_isFar = true,
     .m_edgeSteps = 1,
     .m_wheelSegments = 8},
}};

/// Boats have long wires and planks, which have no need to bend finely, and many small boxes.
constexpr std::array<ShapeDetail, LEVEL_COUNT> BOAT_DETAILS = [] {
    std::array<ShapeDetail, LEVEL_COUNT> details = DETAILS;
    for (ShapeDetail& detail : details) {
        detail.m_longest *= 2.0f;
        detail.m_edgeSteps = detail.m_hasMarks ? detail.m_edgeSteps : 0;
        detail.m_wheelSegments -= detail.m_isFar ? 2 : 0;
    }
    return details;
}();

/// Large aircraft have long smooth faces, whose edges are far apart.
constexpr std::array<ShapeDetail, LEVEL_COUNT> AIRCRAFT_DETAILS = [] {
    std::array<ShapeDetail, LEVEL_COUNT> details = DETAILS;
    for (ShapeDetail& detail : details) {
        detail.m_cell *= 1.6f;
        detail.m_longest *= 4.0f;
        detail.m_edgeSteps = detail.m_hasMarks ? 2 : 0;
        detail.m_wheelSegments -= detail.m_hasRods ? 0 : 3;
    }
    return details;
}();

constexpr std::array<float, LEVEL_COUNT> LEVEL_ERRORS{0.0f, 0.008f, 0.030f, 0.080f, 0.200f};
constexpr float AIRCRAFT_ERROR = 2.2f;

/// How finely the vehicles of `style` are built at `level`.
const ShapeDetail& detailOf(BodyStyle style, std::size_t level) {
    const std::size_t index = std::min(level, LEVEL_COUNT - 1);
    if (isAircraft(style)) {
        return AIRCRAFT_DETAILS[index];
    }
    return isBoat(style) ? BOAT_DETAILS[index] : DETAILS[index];
}

constexpr float DOOR_WIDEST = 1.15f;
constexpr float BONNET_WIDEST = 0.95f;
constexpr float LID_WIDEST = 1.15f;
constexpr float TAILGATE_WIDEST = 1.35f;
constexpr float FLAP_WIDEST = 1.50f;
constexpr float REAR_DOOR_WIDEST = 1.75f;
constexpr float CARGO_DOOR_WIDEST = 2.05f;
/// How far a steering wheel turns from the middle.
constexpr float STEERING_WIDEST = 2.5f * std::numbers::pi_v<float>;
constexpr float HINGE_DEPTH = 0.03f;

/// Adds `first` wherever the first axle has a wheel, and `others` wherever another one has: to the leg of `rig` that
/// the wheel is on, among `parts`, or to `body`.
void placeAtWheels(
    const VehicleFrame& frame,
    const VehicleRig& rig,
    const MeshDraft& first,
    const MeshDraft& others,
    ShapeDraft& parts,
    MeshDraft& body) {
    const Quat about = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, std::numbers::pi_v<float>);
    for (std::size_t axle = 0; axle < frame.m_axleCount; ++axle) {
        for (const bool isLeft : {true, false}) {
            if (frame.hasWheel(axle, isLeft)) {
                const Part leg = rig.legOf(axle, isLeft);
                MeshDraft& carrier = leg == Part::BODY ? body : parts[leg].m_solid;
                carrier.appendPlaced(
                    axle == 0 ? first : others, isLeft ? Quat{} : about, frame.wheelMiddle(axle, isLeft));
            }
        }
    }
}

/// Builds the car, van or lorry that `recipe` describes.
void buildCar(
    const VehicleRecipe& recipe,
    const VehicleFrame& frame,
    const ShapeDetail& detail,
    ShapeDraft& draft,
    WheelDrafts& wheels) {
    const Hull hull(frame);
    const Cabin cabin(frame, hull);
    BodyShell(recipe, frame, hull, cabin, detail).build(draft);
    Fittings(recipe, frame, hull, cabin, detail, draft).build();
    addInterior(recipe, frame, hull, cabin, detail, draft);
    addEngineBay(recipe, frame, hull, cabin, detail, draft);
    if (frame.m_rear == RearKind::BOX) {
        addCargoBody(frame, detail, draft);
    }
    wheels.m_wheel = wheelOf(recipe, frame.frontAxle(), detail);
    wheels.m_hub = hubOf(frame.frontAxle(), detail);
}

}  // namespace

std::size_t VehicleShape::triangleCount(const VehicleFrame& frame) const noexcept {
    std::size_t count = 0;
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        if (VehicleRig::isCovered(static_cast<Part>(part))) {
            continue;
        }
        const bool hasDisc = VehicleRig::isBladed(static_cast<Part>(part));
        count += m_parts[part].m_solid.triangleCount() + (hasDisc ? 0 : m_parts[part].m_glass.triangleCount());
    }
    for (std::size_t axle = 0; axle < frame.m_axleCount; ++axle) {
        const std::size_t hubs = frame.m_axles[axle].m_isSingle ? 1 : 2;
        const std::size_t wheels = frame.m_axles[axle].m_isTwin ? 2 * hubs : hubs;
        count += wheels * wheelAt(axle).triangleCount() + hubs * hubAt(axle).triangleCount();
    }
    return count;
}

std::size_t VehicleShape::coveredTriangleCount() const noexcept {
    std::size_t count = 0;
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        if (VehicleRig::isCovered(static_cast<Part>(part))) {
            count += m_parts[part].m_solid.triangleCount() + m_parts[part].m_glass.triangleCount();
        }
    }
    return count;
}

const ShapeMesh& VehicleShape::wheelAt(std::size_t axle) const noexcept {
    return axle == 0 || m_rearWheel.m_indices.empty() ? m_wheel : m_rearWheel;
}

const ShapeMesh& VehicleShape::hubAt(std::size_t axle) const noexcept {
    return axle == 0 || m_rearHub.m_indices.empty() ? m_hub : m_rearHub;
}

std::array<float, LEVEL_COUNT> levelErrorsOf(BodyStyle style) noexcept {
    std::array<float, LEVEL_COUNT> errors = LEVEL_ERRORS;
    for (float& error : errors) {
        error *= isAircraft(style) ? AIRCRAFT_ERROR : 1.0f;
    }
    return errors;
}

VehicleShape shapeOf(const VehicleRecipe& recipe, std::size_t level) {
    const ShapeDetail& detail = detailOf(recipe.m_body, level);
    const VehicleFrame frame = frameOf(recipe);
    const bool hasOwnRears = isCycle(recipe.m_body) || isAircraft(recipe.m_body);
    ShapeDraft draft;
    WheelDrafts wheels;
    if (isCycle(recipe.m_body)) {
        buildCycle(recipe, detail, draft, wheels);
    } else if (isBoat(recipe.m_body)) {
        buildBoat(recipe, detail, draft);
    } else if (isAircraft(recipe.m_body)) {
        buildAircraft(recipe, detail, draft, wheels);
    } else {
        buildCar(recipe, frame, detail, draft, wheels);
    }
    if (detail.m_longest > 0.0f) {
        for (PartDraft& part : draft.m_parts) {
            part.m_solid.split(detail.m_longest);
            part.m_glass.split(detail.m_longest);
        }
    }
    VehicleShape shape;
    shape.m_twinOffset = frame.m_axleCount > 0 ? 0.5f * twinDistance(frame.lastAxle()) : 0.0f;
    if (level >= FIRST_WHOLE_LEVEL) {
        const VehicleRig rig = rigOf(recipe);
        MeshDraft whole;
        if (hasOwnRears) {
            placeAtWheels(frame, rig, wheels.m_hub, wheels.m_rearHub, draft, whole);
        }
        if (level >= FIRST_LEVEL_WITHOUT_WHEELS) {
            placeAtWheels(frame, rig, wheels.m_wheel, hasOwnRears ? wheels.m_rearWheel : wheels.m_wheel, draft, whole);
        } else {
            shape.m_wheel = wheels.m_wheel.take();
            shape.m_rearWheel = wheels.m_rearWheel.take();
        }
        for (std::size_t index = 0; index < PART_COUNT; ++index) {
            PartDraft& part = draft.m_parts[index];
            if (VehicleRig::isSwinging(static_cast<Part>(index))) {
                shape.m_parts[index] = {part.m_solid.take(), part.m_glass.take()};
                continue;
            }
            whole.append(part.m_solid);
            whole.append(part.m_glass);
        }
        shape.m_parts[static_cast<std::size_t>(Part::BODY)].m_solid = whole.take();
        return shape;
    }
    for (std::size_t index = 0; index < PART_COUNT; ++index) {
        shape.m_parts[index] = {draft.m_parts[index].m_solid.take(), draft.m_parts[index].m_glass.take()};
    }
    shape.m_wheel = wheels.m_wheel.take();
    shape.m_hub = wheels.m_hub.take();
    shape.m_rearWheel = wheels.m_rearWheel.take();
    shape.m_rearHub = wheels.m_rearHub.take();
    return shape;
}

VehicleRig rigOf(const VehicleRecipe& recipe) {
    if (isCycle(recipe.m_body)) {
        return cycleRigOf(recipe);
    }
    if (isBoat(recipe.m_body)) {
        return boatRigOf(recipe);
    }
    if (isAircraft(recipe.m_body)) {
        return aircraftRigOf(recipe);
    }
    const VehicleFrame frame = frameOf(recipe);
    const Hull hull(frame);
    const Cabin cabin(frame, hull);
    const BodySeams seams = BodySeams::of(frame, hull, cabin);
    const InteriorPlan interior = interiorOf(recipe, frame);
    VehicleRig rig;
    rig[Part::BODY].m_isThere = true;

    const auto addPair = [&](Part left, Part right, const Vec3& pivot, float widest, bool comesOff) {
        rig[left] = {true, pivot, {0.0f, -1.0f, 0.0f}, widest, comesOff};
        rig[right] = {true, {-pivot.x, pivot.y, pivot.z}, {0.0f, 1.0f, 0.0f}, widest, comesOff};
    };
    const auto hingeAt = [&](float around) {
        const Vec3 at = hull.wall(around, 0.6f).m_position;
        return Vec3{at.x - HINGE_DEPTH, at.y, at.z};
    };
    addPair(Part::DOOR_FRONT_LEFT, Part::DOOR_FRONT_RIGHT, hingeAt(seams.m_doorStart.at(0.6f)), DOOR_WIDEST, true);
    if (frame.m_doorsPerSide > 1) {
        addPair(Part::DOOR_REAR_LEFT, Part::DOOR_REAR_RIGHT, hingeAt(seams.m_doorMiddle.at(0.6f)), DOOR_WIDEST, true);
    }
    const Vec3 foot = mirrorsOf(frame, hull).m_foot;
    addPair(Part::MIRROR_LEFT, Part::MIRROR_RIGHT, foot, 0.0f, true);
    rig[Part::MIRROR_LEFT].m_carrier = Part::DOOR_FRONT_LEFT;
    rig[Part::MIRROR_RIGHT].m_carrier = Part::DOOR_FRONT_RIGHT;
    const Vec3 scuttle = hull.cover(0.0f, frame.m_cowl + 0.07f).m_position;
    rig[Part::BONNET] = {true, scuttle, {-1.0f, 0.0f, 0.0f}, BONNET_WIDEST, true};
    const Vec3 tail = hull.wall(3.0f, Hull::BUMPER_TOP).m_position;
    switch (frame.m_rear) {
        case RearKind::BOOT: {
            const Vec3 pivot = hull.cover(0.0f, frame.m_rearBase - 0.07f).m_position;
            rig[Part::BOOT] = {true, pivot, {1.0f, 0.0f, 0.0f}, LID_WIDEST, true};
            break;
        }
        case RearKind::TAILGATE:
            rig[Part::BOOT] = {true, cabin.wall(3.0f, 1.0f).m_position, {1.0f, 0.0f, 0.0f}, TAILGATE_WIDEST, true};
            break;
        case RearKind::BED:
            rig[Part::BOOT] = {true, tail + Vec3{0.0f, 0.01f, HINGE_DEPTH}, {-1.0f, 0.0f, 0.0f}, FLAP_WIDEST, true};
            break;
        case RearKind::BARN_DOORS: {
            const Vec3 pivot = rearHingeAt(hull, seams, REAR_HINGES[1]);
            addPair(Part::BOOT, Part::BOOT_RIGHT, pivot, REAR_DOOR_WIDEST, true);
            break;
        }
        case RearKind::BOX:
            addPair(Part::BOOT, Part::BOOT_RIGHT, cargoDoorOf(frame).m_hinge, CARGO_DOOR_WIDEST, true);
            break;
    }
    const Vec3 nose = hull.wall(0.0f, Hull::BUMPER_TOP).m_position;
    rig[Part::BUMPER_FRONT] = {.m_isThere = true, .m_pivot = nose, .m_comesOff = true};
    rig[Part::BUMPER_REAR] = {.m_isThere = frame.m_rear != RearKind::BOX, .m_pivot = tail, .m_comesOff = true};
    rig[Part::ENGINE].m_isThere = true;
    rig[Part::STEERING_WHEEL] = {true, interior.m_steeringWheel, interior.m_column, STEERING_WIDEST, false};

    rig.m_driver = interior.m_driver;
    rig.m_passenger = interior.m_passenger;
    const ExhaustPlan exhausts = exhaustsOf(recipe, frame, hull);
    rig.m_exhausts = exhausts.m_ends;
    rig.m_exhaustCount = exhausts.m_count;
    rig.m_headLamp = hull.wall(hull.aroundFromNose(0.68f * hull.distanceAt(1.0f)), 0.78f).m_position;
    rig.m_tailLamp = hull.wall(hull.aroundFromTail(0.75f * frame.m_halfWidth), 0.80f).m_position;
    const CargoBox box = cargoBoxOf(frame);
    if (frame.m_rear == RearKind::BOX) {
        rig.m_tailLamp = {0.78f * box.m_half.x, box.m_middle.y - box.m_half.y - 0.12f, frame.m_tail};
    }

    const auto mount = [&](Mount place) -> Vec3& { return rig.m_mounts[static_cast<std::size_t>(place)]; };
    const float roofMiddle = 0.5f * (frame.m_roofFront + frame.m_roofRear);
    const float bonnetMiddle = 0.5f * (frame.m_cowl + hull.edge(0.0f).z);
    const float doorMiddle = 0.5f * (seams.m_doorStart.at(0.6f) + seams.m_doorMiddle.at(0.6f));
    mount(Mount::NOSE) = hull.wall(0.0f, 0.5f * Hull::BUMPER_TOP).m_position;
    mount(Mount::BONNET) = hull.cover(0.0f, bonnetMiddle).m_position;
    mount(Mount::ROOF) = cabin.roof(0.0f, roofMiddle).m_position;
    mount(Mount::BOOT) = mount(Mount::ROOF);
    if (frame.m_rear == RearKind::BOOT) {
        mount(Mount::BOOT) = hull.cover(0.0f, 0.5f * (frame.m_rearBase + hull.edge(3.0f).z)).m_position;
    } else if (frame.m_rear == RearKind::BED) {
        const float along = 0.5f * (frame.m_rearBase + frame.m_tail);
        mount(Mount::BOOT) = {0.0f, frame.m_waist.at(along) - BED_DEPTH, along};
    } else if (frame.m_rear == RearKind::BOX) {
        mount(Mount::BOOT) = box.m_middle + Vec3{0.0f, box.m_half.y, 0.0f};
    }
    mount(Mount::TAIL) = frame.m_rear == RearKind::BOX ? Vec3{0.0f, box.m_middle.y - box.m_half.y, frame.m_tail}
                                                       : hull.wall(3.0f, 0.5f * Hull::BUMPER_TOP).m_position;
    mount(Mount::LEFT_SIDE) = hull.wall(doorMiddle, 0.6f).m_position;
    mount(Mount::RIGHT_SIDE) = mount(Mount::LEFT_SIDE) * Vec3{-1.0f, 1.0f, 1.0f};
    return rig;
}

}  // namespace MakersDozen::Vehicles
