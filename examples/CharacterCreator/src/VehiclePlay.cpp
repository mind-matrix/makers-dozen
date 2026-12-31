#include "VehiclePlay.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "MakersDozen/Creator/Soles.h"
#include "MakersDozen/Driving/BoatsInWater.h"
#include "MakersDozen/Driving/DrivingSetup.h"
#include "MakersDozen/Vehicles/DriverPlace.h"
#include "MakersDozen/Vehicles/Showroom.h"
#include "RandomVehicle.h"
#include "StandingFeet.h"

namespace MakersDozen::CharacterCreator {

namespace {

using Junk::Animation::Standing;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Vehicles::BodyStyle;

constexpr std::string_view TAG = "CharacterCreator";
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr float HALF_TURN = std::numbers::pi_v<float>;
constexpr std::array<std::string_view, static_cast<std::size_t>(BodyStyle::COUNT)> NAMES{
    "coupe",
    "saloon",
    "hatchback",
    "estate",
    "off-roader",
    "pickup",
    "van",
    "lorry",
    "scooter",
    "racing_bike",
    "dirt_bike",
    "quad_bike",
    "bicycle",
    "rowing_boat",
    "kayak",
    "jet_ski",
    "inflatable_boat",
    "motor_boat",
    "sailing_dinghy",
    "catamaran",
    "sailing_yacht",
    "light_helicopter",
    "transport_helicopter",
    "airliner",
    "regional_airliner",
    "fighter_jet",
    "twin_fighter_jet",
    "floatplane",
    "flying_boat"};

/// How close to the vehicle, and to where the character gets in, the player can ask for that, in metres.
constexpr float NEAR = 1.3f;
constexpr float NEAR_SPOT = 2.4f;
/// From how much on the player walks away rather than on to the vehicle.
constexpr float STAYS = 0.2f;
/// How fast the vehicle may be for someone to get out, on land and on the water, in metres a second, and how high.
constexpr float STILL = 0.7f;
constexpr float DRIFTS = 1.6f;
constexpr float LANDED = 0.6f;
/// How far a boat may be from its berth to get out onto the pier, in metres and in radians.
constexpr float BERTH = 0.4f;
constexpr float BERTH_TURN = 0.2f;
/// How far ropes give at the berth: the pull and the damping for each kilogram.
constexpr float ROPES = 5.0f;
constexpr float ROPES_DAMP = 3.0f;
/// How much of the throttle casts a boat off.
constexpr float CASTS_OFF = 0.05f;
/// The room that someone needs to stand, how much a floor may be out of level there and how high it is looked for.
constexpr float ROOM = 0.24f;
constexpr float UNEVEN = 0.35f;
constexpr float SEARCHES = 1.9f;
/// Where the character on foot waits while it rides, out of everyone's way.
constexpr float OUT_OF_THE_WAY = -200.0f;
constexpr float WAVES = 0.10f;
constexpr Vec3 WIND{3.0f, 0.0f, 2.6f};
/// How far ahead and how high up a driver looks, in metres, and how far into a bend with the wheel turned all the way,
/// in radians.
constexpr float LOOKS_AHEAD = 12.0f;
constexpr float EYE_LEVEL = 1.3f;
constexpr float LOOKS_INTO_BENDS = 0.6f;
constexpr float REPORTS_AFTER = 0.2f;
constexpr float KILOMETRES_AN_HOUR = 3.6f;
constexpr float DEGREES = 180.0f / HALF_TURN;

std::string_view kindOf(BodyStyle style) noexcept {
    if (Vehicles::isBoat(style)) {
        return Vehicles::isRowed(style) ? "rowed" : Vehicles::isSailed(style) ? "sailed" : "boat";
    }
    if (Vehicles::isAircraft(style)) {
        return Vehicles::isHelicopter(style) ? "helicopter" : Vehicles::isSeaplane(style) ? "seaplane" : "plane";
    }
    return Vehicles::isCycle(style) ? "cycle" : "car";
}

float headingOf(const Quat& rotation) noexcept {
    const Vec3 ahead = rotate(rotation, Vec3{0.0f, 0.0f, 1.0f});
    return std::atan2(ahead.x, ahead.z);
}

std::string rounded(float value) {
    return std::to_string(std::lround(value));
}

Standing toWorld(const Transform& body, const Standing& standing) noexcept {
    return {
        .m_place = body.translation + rotate(body.rotation, standing.m_place),
        .m_heading = headingOf(body.rotation) + standing.m_heading};
}

}  // namespace

VehiclePlay::VehiclePlay(const Surroundings& surroundings) : m_surroundings(surroundings) {
}

VehiclePlay::~VehiclePlay() {
    m_surroundings.m_animator.stopSteering();
}

std::unique_ptr<VehiclePlay> VehiclePlay::create(const Surroundings& surroundings) {
    std::unique_ptr<VehiclePlay> play(new VehiclePlay(surroundings));
    play->m_kit = Vehicles::VehicleKit::create(surroundings.m_renderer, surroundings.m_scene, surroundings.m_tier, 1);
    play->m_input = Driving::DriverInput::create();
    if (play->m_kit == nullptr || play->m_input == nullptr) {
        JUNK_LOG_ERROR(TAG, "createVehiclePlayFailed: reason=device");
        return nullptr;
    }
    play->measure();
    return play;
}

bool VehiclePlay::bring(const std::optional<Vehicles::VehicleRecipe>& recipe) {
    const std::optional<BodyStyle> last = m_vehicle == nullptr ? std::nullopt : std::optional(frame().m_style);
    const Vehicles::VehicleRecipe next = recipe.has_value() ? *recipe : randomVehicle(m_random, last);
    m_state = State::FAR;
    m_approach.reset();
    m_rider.reset();
    m_car.reset();
    m_vehicle.reset();
    m_reported.clear();
    m_vehicle = m_kit->vehicle(next);
    if (m_vehicle == nullptr) {
        JUNK_LOG_ERROR(TAG, "bringVehicleFailed: reason=device");
        return false;
    }
    m_plan = groundPlanFor(next);
    m_rider = std::make_unique<Riding::Rider>(m_surroundings.m_figure, next);
    m_input->setStyle(next.m_body);
    m_isMoored = isAfloat();

    if (!isAfloat()) {
        m_water.reset();
    } else if (m_water == nullptr) {
        m_water = Water::WaterSurface::create(m_surroundings.m_renderer, m_surroundings.m_scene, m_surroundings.m_tier);
    }
    if (isAfloat() && m_water == nullptr) {
        return false;
    }
    if (m_water != nullptr) {
        const bool isWide = Driving::groundOf(m_plan.m_place) == Vehicles::Ground::LAKE;
        m_water->setLook({.m_haze = isWide ? Vehicles::COUNTRY_HAZE : 0.0f});
        m_water->show(true);
        const float away = m_plan.m_start.m_place.x > m_plan.m_vehicle.translation.x ? -1.0f : 1.0f;
        m_lake.setWeather({.m_waves = WAVES, .m_wind = {away * WIND.x, WIND.y, WIND.z}});
        m_lake.wakes().clear();
        m_lake.spray().clear();
    }
    m_car = Driving::DrivenVehicle::create(
        m_surroundings.m_world,
        *m_vehicle,
        m_plan.m_vehicle,
        {.m_layer = LAYER, .m_looseLayer = LOOSE_LAYER, .m_lake = &m_lake});
    if (m_car == nullptr ||
        !m_surroundings.m_course.setUp(m_plan.m_obstacles, isAfloat() ? &m_lake : nullptr, m_plan.m_shore)) {
        JUNK_LOG_ERROR(TAG, "bringVehicleFailed: reason=world");
        return false;
    }
    m_mount = Riding::mountOf(*m_vehicle, m_car->bodyAt(1.0f), {});
    return true;
}

Junk::Physics::QueryFilter VehiclePlay::withoutVehicle(const Roaming::Roamer& roamer) noexcept {
    Junk::Physics::QueryFilter filter = roamer.filter();
    filter.m_layers &= ~(1U << LAYER) & ~(1U << LOOSE_LAYER);
    return filter;
}

const GroundPlan& VehiclePlay::plan() const noexcept {
    return m_plan;
}

void VehiclePlay::measure() {
    const Creator::CharacterModel& model = m_surroundings.m_model;
    const Creator::Animator& animator = m_surroundings.m_animator;
    m_surroundings.m_figure.setBody(
        model.body(), model.wornClothes(), animator.fingerEnds(), model.soles().ground(), animator.legLength());
}

void VehiclePlay::setBody(Roaming::Roamer& roamer) {
    measure();
    m_rider = std::make_unique<Riding::Rider>(m_surroundings.m_figure, m_vehicle->recipe());
    if (m_state == State::BOARDED || m_state == State::DRIVEN) {
        sit(roamer);
        return;
    }
    if (m_state == State::LEFT) {
        m_state = State::NEAR;
        m_surroundings.m_camera.ride(false, true);
    }
    m_surroundings.m_animator.steer(roamer, roamer.floor());
}

bool VehiclePlay::isAfloat() const noexcept {
    return Vehicles::isAfloat(frame().m_style);
}

bool VehiclePlay::isEnteredAtOnce() const noexcept {
    return m_plan.m_isOutOfReach || m_rider->driverPlace().m_wayIn == Vehicles::WayIn::LADDER;
}

bool VehiclePlay::isLowDown() const noexcept {
    return m_rider->driverPlace().m_wayIn == Vehicles::WayIn::OVER_SIDE;
}

Transform VehiclePlay::level() const {
    const Transform& body = m_mount.m_body;
    return {.translation = body.translation, .rotation = Quat::fromAxisAngle(UP, headingOf(body.rotation))};
}

std::optional<float>
VehiclePlay::floorAt(const Vec3& place, const Vec3& away, float reach, const Roaming::Roamer& roamer) const {
    const Junk::Physics::QueryFilter floors = withoutVehicle(roamer);
    const Vec3 along = cross(UP, away);
    std::optional<float> floor;
    for (const Vec3& aside : {Vec3{}, away * ROOM, along * ROOM, along * -ROOM}) {
        const std::optional<Junk::Physics::RayHit> hit =
            m_surroundings.m_world.castRay(place + aside + UP * SEARCHES, UP * -(SEARCHES + reach), floors);
        if (!hit.has_value() || std::abs(hit->m_point.y - floor.value_or(place.y)) > reach) {
            return std::nullopt;
        }
        floor = floor.value_or(hit->m_point.y);
    }
    return floor;
}

std::optional<Standing> VehiclePlay::besideIt(const Roaming::Roamer& roamer) const {
    const Transform body = level();
    float ground = isAfloat() ? Driving::PIER_HEIGHT - body.translation.y : 0.0f;
    const Standing first = toWorld(body, m_rider->spot(ground));
    const Vec3 away = rotate(body.rotation, Vec3{m_rider->driverPlace().m_side, 0.0f, 0.0f});
    const std::optional<float> floor = floorAt(first.m_place, away, UNEVEN, roamer);
    if (!floor.has_value()) {
        return std::nullopt;
    }
    ground = *floor - body.translation.y;
    return toWorld(body, m_rider->spot(ground));
}

std::optional<Standing> VehiclePlay::somewhereNear(const Roaming::Roamer& roamer) const {
    constexpr int TURNS = 12;
    constexpr int RINGS = 4;
    const Transform body = level();
    const Junk::Core::Aabb space = frame().extent();
    for (int ring = 1; ring <= RINGS; ++ring) {
        for (int turn = 0; turn < TURNS; ++turn) {
            const float angle = 2.0f * HALF_TURN * static_cast<float>(turn) / static_cast<float>(TURNS);
            const float away = static_cast<float>(ring);
            const Vec3 off{
                std::cos(angle) * (frame().m_halfWidth + away), 0.0f, std::sin(angle) * (space.max.z + away)};
            const Vec3 place = body.translation + rotate(body.rotation, off);
            const std::optional<float> floor =
                floorAt(place, normalize(rotate(body.rotation, off)), SEARCHES - 0.1f, roamer);
            if (floor.has_value()) {
                return Standing{.m_place = {place.x, *floor, place.z}, .m_heading = std::atan2(-off.x, -off.z)};
            }
        }
    }
    return std::nullopt;
}

bool VehiclePlay::isNear(const Roaming::Roamer& roamer) const {
    const Vec3& feet = roamer.standing().m_place;
    if (m_plan.m_isOutOfReach) {
        return length(feet - m_plan.m_landing.m_place) < NEAR_SPOT;
    }
    const std::optional<Standing> spot = besideIt(roamer);
    if (!spot.has_value() || std::abs(feet.y - spot->m_place.y) > UNEVEN) {
        return false;
    }
    const Transform body = level();
    const Vec3 off = rotate(conjugate(body.rotation), feet - body.translation);
    const float along = std::max({off.z - frame().m_nose, frame().m_tail - off.z, 0.0f});
    const float aside = std::max(std::abs(off.x) - frame().m_halfWidth, 0.0f);
    return length(feet - spot->m_place) < NEAR_SPOT || std::hypot(along, aside) < NEAR;
}

bool VehiclePlay::canGetOut() const {
    const bool isAdrift = Vehicles::isBoat(frame().m_style) && !isAtBerth();
    return m_state == State::DRIVEN && (isAdrift || m_car->isDown() || isStill());
}

bool VehiclePlay::isStill() const {
    const bool isUp = Vehicles::isAircraft(frame().m_style) && m_car->height() > LANDED;
    return !isUp && length(m_car->velocity()) < (isAfloat() ? DRIFTS : STILL);
}

bool VehiclePlay::isAtBerth() const {
    const Vec3 off = m_mount.m_body.translation - m_plan.m_vehicle.translation;
    const float turned =
        std::remainder(headingOf(m_mount.m_body.rotation) - headingOf(m_plan.m_vehicle.rotation), 2.0f * HALF_TURN);
    return std::hypot(off.x, off.z) < BERTH && std::abs(turned) < BERTH_TURN;
}

Roaming::RoamWish VehiclePlay::steer(const Roaming::RoamWish& wish, bool uses, Roaming::Roamer& roamer, float seconds) {
    const bool near = roamer.doing() == Roaming::Doing::GOING && !m_car->isDown() && isStill() && isNear(roamer);
    if (m_state == State::APPROACHED && (length(wish.m_way) > STAYS || wish.m_jumps)) {
        m_approach.reset();
        m_state = State::NEAR;
    }
    if (m_state != State::APPROACHED) {
        m_state = near ? State::NEAR : State::FAR;
    }
    if (m_state == State::NEAR && uses) {
        const std::optional<Standing> goal = m_plan.m_isOutOfReach ? std::optional(m_plan.m_landing) : besideIt(roamer);
        if (goal.has_value()) {
            m_state = State::APPROACHED;
            m_approach.emplace(
                *goal,
                Roaming::Footprint{
                    .m_middle = m_mount.m_body.translation,
                    .m_heading = headingOf(m_mount.m_body.rotation),
                    .m_halfAcross = frame().m_halfWidth,
                    .m_halfAlong = 0.5f * (frame().m_nose - frame().m_tail)});
        }
    }
    if (m_state != State::APPROACHED) {
        return wish;
    }
    const Roaming::RoamWish does = m_approach->advance(roamer.standing(), roamer.velocity(), seconds);
    if (m_approach->isThere() && !isEnteredAtOnce()) {
        getIn(roamer);
        return {.m_facing = roamer.standing().m_heading};
    }
    if (m_approach->isThere() || m_approach->hasFailed()) {
        m_surroundings.m_cut.to([this, &roamer] { sit(roamer); });
        return {.m_facing = m_approach->goal().m_heading};
    }
    return does;
}

void VehiclePlay::getIn(Roaming::Roamer& roamer) {
    m_rider->board(
        m_mount,
        roamer.standing(),
        standingFeet(m_surroundings.m_figure, m_surroundings.m_space, m_surroundings.m_animator, roamer.place()),
        roamer);
    m_surroundings.m_animator.steer(*m_rider, roamer.floor());
    m_state = State::BOARDED;
    m_approach.reset();
    if (isLowDown()) {
        m_surroundings.m_camera.ride(true, false);
    }
}

void VehiclePlay::sit(Roaming::Roamer& roamer) {
    m_approach.reset();
    m_rider->sit(m_mount);
    m_surroundings.m_animator.steer(*m_rider, roamer.floor());
    m_state = State::DRIVEN;
    roamer.moveTo({.m_place = m_mount.m_body.translation + UP * OUT_OF_THE_WAY});
    m_surroundings.m_camera.ride(true, true);
}

void VehiclePlay::getOut(Roaming::Roamer& roamer) {
    const bool isAshore = !isAfloat() || (isAtBerth() && !m_plan.m_isOutOfReach);
    const std::optional<Standing> spot = isAshore ? besideIt(roamer) : std::nullopt;
    if (spot.has_value() && !m_car->isDown() && !isEnteredAtOnce()) {
        m_isMoored = isAfloat();
        roamer.moveTo(*spot);
        m_rider->leave(m_mount, *spot, roamer);
        m_state = State::LEFT;
        if (!isLowDown()) {
            goBehind(*spot, roamer, false);
        }
        return;
    }
    m_surroundings.m_cut.to([this, &roamer] {
        std::optional<Standing> place = isAfloat() || m_car->isDown() ? std::nullopt : besideIt(roamer);
        if (!place.has_value() && !isAfloat()) {
            place = somewhereNear(roamer);
            if (place.has_value() && m_car->isDown()) {
                m_car->reset(level());
            }
        }
        if (!place.has_value()) {
            takeBack();
            place = m_plan.m_isOutOfReach ? std::optional(m_plan.m_landing) : besideIt(roamer);
        }
        stand(place.value_or(m_plan.m_start), roamer);
    });
}

void VehiclePlay::stand(const Standing& standing, Roaming::Roamer& roamer) {
    roamer.moveTo(standing);
    m_surroundings.m_animator.steer(roamer, roamer.floor());
    m_state = State::NEAR;
    goBehind(standing, roamer, true);
}

void VehiclePlay::goBehind(const Standing& standing, const Roaming::Roamer& roamer, bool atOnce) {
    TestCamera& camera = m_surroundings.m_camera;
    camera.onFoot().goBehind(headingOf(m_mount.m_body.rotation));
    camera.onFoot().follow(
        standing.m_place,
        {},
        m_surroundings.m_model.body().m_height,
        -1.0f,
        m_surroundings.m_world,
        withoutVehicle(roamer));
    camera.ride(false, atOnce);
}

void VehiclePlay::takeBack() {
    m_car->reset(m_plan.m_vehicle);
    m_isMoored = isAfloat();
    m_mount.m_body = m_plan.m_vehicle;
}

void VehiclePlay::drive(
    std::span<const Junk::Platform::Event> events,
    const Driving::Controls& extra,
    bool uses,
    Roaming::Roamer& roamer) {
    m_input->update(events);
    if (uses && canGetOut()) {
        getOut(roamer);
    }
    m_input->setExtra(extra);
    m_controls = {};
    if (m_state == State::DRIVEN && !m_surroundings.m_cut.isOnItsWay()) {
        m_controls = m_input->controls();
        const bool castsOff = std::max(std::abs(m_controls.m_throttle), std::abs(m_controls.m_climb)) > CASTS_OFF;
        m_isMoored = m_isMoored && !castsOff;
        return;
    }
    const BodyStyle style = frame().m_style;
    if (Vehicles::isAircraft(style) && !Vehicles::isHelicopter(style)) {
        m_controls.m_throttle = m_car->throttle() > 0.0f ? -1.0f : 0.0f;
    }
    m_controls.m_handBrake = 1.0f;
}

void VehiclePlay::beforeStep(float seconds) {
    m_car->drive(m_controls, seconds);
    if (!m_isMoored) {
        return;
    }
    const float mass = Driving::massOf(m_vehicle->recipe());
    const Transform body = m_car->bodyAt(1.0f);
    const Vec3 off = m_plan.m_vehicle.translation - body.translation;
    const Vec3 goes = m_car->velocity();
    const Vec3 pull{ROPES * off.x - ROPES_DAMP * goes.x, 0.0f, ROPES * off.z - ROPES_DAMP * goes.z};
    m_surroundings.m_world.addForce(m_car->body(), pull * mass);
    const float turned =
        std::remainder(headingOf(m_plan.m_vehicle.rotation) - headingOf(body.rotation), 2.0f * HALF_TURN);
    const float reach = 0.25f * (frame().m_nose - frame().m_tail);
    m_surroundings.m_world.addTorque(m_car->body(), UP * (mass * reach * reach * ROPES * turned));
}

void VehiclePlay::afterStep(float seconds) {
    std::ignore = m_car->advance(seconds);
    if (isAfloat()) {
        m_lake.wakes().follow(m_car->place().m_body.translation);
        m_lake.advance(seconds);
    }
    if (Vehicles::isAircraft(frame().m_style)) {
        const Vec3 at = m_car->place().m_body.translation;
        const auto cells = [](float along) { return std::round(along / Vehicles::AIRFIELD_PERIOD); };
        const Vec3 passed{cells(at.x), 0.0f, cells(at.z)};
        if (passed.x != 0.0f || passed.z != 0.0f) {
            m_car->move(passed * -Vehicles::AIRFIELD_PERIOD);
        }
    }
}

void VehiclePlay::light() {
    const BodyStyle style = frame().m_style;
    if (Vehicles::isBoat(style)) {
        return;
    }
    Vehicles::VehicleLights lights;
    if (Vehicles::isAircraft(style)) {
        lights.m_beacons = m_state == State::DRIVEN;
    } else if (m_state == State::DRIVEN) {
        lights.m_brake = m_controls.m_throttle * m_car->speed() < 0.0f || m_controls.m_handBrake > 0.0f;
        lights.m_reverse = m_car->gear() < 0;
    }
    m_vehicle->setLights(lights);
}

void VehiclePlay::show(float seconds, float share, const PictureSize& picture, Roaming::Roamer& roamer) {
    TestCamera& camera = m_surroundings.m_camera;
    light();
    if (m_state == State::BOARDED || m_state == State::LEFT) {
        m_vehicle->open(m_rider->door(), m_rider->doorOpen());
    }
    const float pixelsPerMetre = 0.5f * picture.m_height / std::tan(0.5f * camera.lens().verticalFovRadians);
    m_car->draw(seconds, camera.transform().translation, pixelsPerMetre, share);
    m_mount = Riding::mountOf(*m_vehicle, m_car->bodyAt(share), m_car->velocity());
    camera.riding().setClearWidth(picture.m_aspect);
    camera.riding().follow(frame(), m_mount.m_body, m_mount.m_velocity, seconds);
    if (isRidden()) {
        m_rider->advance(seconds, m_mount);
    }
    if (m_state == State::BOARDED && m_rider->doing() == Riding::Rider::Doing::SITTING) {
        m_state = State::DRIVEN;
        roamer.moveTo({.m_place = m_mount.m_body.translation + UP * OUT_OF_THE_WAY});
        camera.ride(true, false);
    } else if (m_state == State::LEFT && m_rider->doing() == Riding::Rider::Doing::GONE) {
        m_state = State::NEAR;
        m_surroundings.m_animator.steer(roamer, roamer.floor());
        if (isLowDown()) {
            goBehind(roamer.standing(), roamer, false);
        }
    }
    if (isAfloat() && !drawWater(m_car->placeAt(share))) {
        JUNK_LOG_ERROR(TAG, "drawWaterFailed: reason=device");
    }
    report(roamer, seconds);
}

bool VehiclePlay::drawWater(const Vehicles::VehiclePlace& place) {
    Driving::BoatsInWater boats;
    boats.add(*m_vehicle, place);
    return m_water->update(m_lake, m_surroundings.m_camera.transform().translation, boats.m_openings, boats.m_mirrors);
}

void VehiclePlay::report(const Roaming::Roamer& roamer, float seconds) {
    const auto word = [this]() -> std::string_view {
        switch (m_state) {
            case State::FAR:
                break;
            case State::NEAR:
                return "near";
            case State::APPROACHED:
            case State::BOARDED:
            case State::LEFT:
                return "moving";
            case State::DRIVEN:
                if (m_car->isDown()) {
                    return "down";
                }
                if (!canGetOut()) {
                    return "driven";
                }
                return isAfloat() && !isAtBerth() ? "adrift" : "stopped";
        }
        return "far";
    };
    const BodyStyle style = frame().m_style;
    std::string now = std::string(NAMES[static_cast<std::size_t>(style)]) + ' ' + std::string(kindOf(style)) + ' ' +
                      std::string(word());
    if (now != m_reported) {
        m_reported = std::move(now);
        m_surroundings.m_port.report("vehicle", m_reported);
    }
    m_sinceReport += seconds;
    if (m_sinceReport < REPORTS_AFTER) {
        return;
    }
    m_sinceReport = 0.0f;
    if (m_state == State::FAR) {
        reportWay(roamer);
    } else if (m_state == State::DRIVEN) {
        m_surroundings.m_port.report(
            "drive",
            rounded(std::abs(m_car->speed()) * KILOMETRES_AN_HOUR) + ' ' + rounded(m_car->height()) + ' ' +
                rounded(m_car->throttle() * 100.0f));
    }
}

void VehiclePlay::reportWay(const Roaming::Roamer& roamer) {
    const std::optional<Standing> spot = m_plan.m_isOutOfReach ? std::optional(m_plan.m_landing) : besideIt(roamer);
    const Vec3 way = (spot.has_value() ? spot->m_place : middle()) - roamer.standing().m_place;
    const float aside =
        std::remainder(m_surroundings.m_camera.onFoot().heading() - std::atan2(way.x, way.z), 2.0f * HALF_TURN);
    m_surroundings.m_port.report("way", rounded(aside * DEGREES) + ' ' + rounded(std::hypot(way.x, way.z)));
}

bool VehiclePlay::isWithinReach() const noexcept {
    return m_state == State::NEAR;
}

bool VehiclePlay::isRidden() const noexcept {
    return m_state == State::BOARDED || m_state == State::DRIVEN || m_state == State::LEFT;
}

bool VehiclePlay::isDriven() const noexcept {
    return m_state == State::DRIVEN;
}

const Creator::CharacterPlace& VehiclePlay::rider() const noexcept {
    return m_rider->place();
}

const Vehicles::VehicleFrame& VehiclePlay::frame() const noexcept {
    return m_vehicle->frame();
}

std::optional<Vec3> VehiclePlay::pointOfInterest() const {
    if (m_state == State::DRIVEN) {
        const Transform vehicle = level();
        const Quat turn = vehicle.rotation * Quat::fromAxisAngle(UP, LOOKS_INTO_BENDS * m_controls.m_steer);
        return vehicle.translation + rotate(turn, Vec3{0.0f, EYE_LEVEL, LOOKS_AHEAD});
    }
    if (m_state == State::NEAR || m_state == State::APPROACHED) {
        return middle() + Vec3{0.0f, EYE_LEVEL, 0.0f};
    }
    return std::nullopt;
}

const Vec3& VehiclePlay::middle() const noexcept {
    return m_mount.m_body.translation;
}

std::optional<float> VehiclePlay::waterAt(const Vec3& point) const {
    return isAfloat() ? std::optional(m_lake.at(point.x, point.z).m_height) : std::nullopt;
}

}  // namespace MakersDozen::CharacterCreator
