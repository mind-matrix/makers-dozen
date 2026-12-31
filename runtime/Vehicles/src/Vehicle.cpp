#include "MakersDozen/Vehicles/Vehicle.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <optional>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Render/Light.h"
#include "Junk/Render/LodSelection.h"
#include "Junk/Render/MeshRenderer.h"
#include "Junk/Render/Occluder.h"
#include "VehicleDesign.h"
#include "VehicleLook.h"
#include "VehicleStore.h"

namespace MakersDozen::Vehicles {

namespace Render = Junk::Render;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

namespace {

constexpr std::string_view TAG = "Vehicles";
constexpr float PI = std::numbers::pi_v<float>;
/// How long a part takes to open, in seconds.
constexpr float OPENING_SECONDS = 0.9f;
/// How often the rear wheel of a bicycle turns while its cranks turn once.
constexpr float CRANK_RATIO = 2.4f;
/// How quickly lamps reach their brightness, in one over seconds.
constexpr float LAMP_RATE = 22.0f;
/// The change of a lamp's brightness that is worth telling the shaders.
constexpr float LAMP_STEP = 0.004f;
constexpr float TAIL_LEVEL = 0.35f;
/// How long an indicator takes to blink once, and how much of that it is lit.
constexpr float BLINK_SECONDS = 0.70f;
constexpr float BLINK_SHARE = 0.52f;
/// How long the beacons take for their flashes, in seconds: two at the left, then two at the right.
constexpr float BEACON_SECONDS = 0.80f;
constexpr Vec3 BEAM_COLOUR{1.0f, 0.93f, 0.80f};
/// The light of both head lamps at their brightest, in candela, against a sun of a few lux.
constexpr float BEAM_INTENSITY = 420.0f;
constexpr float BEAM_RANGE = 45.0f;
constexpr float BEAM_INNER = 0.12f;
constexpr float BEAM_OUTER = 0.52f;
/// How far the beam points down, in radians.
constexpr float BEAM_DIP = 0.09f;
/// How far off, in metres, a vehicle that is drawn as a whole is when some of its parts are open or gone.
constexpr float OPEN_ERROR = 0.12f;
/// Where a bumper that hangs down at one end is still held at the other, against half the width of the vehicle.
constexpr float HELD_AT = 0.8f;
constexpr float OCCLUDER_STRENGTH = 0.9f;
constexpr float OCCLUDER_RANGE = 1.7f;

/// How flat a sail is at most, against a full one.
constexpr float LEAST_FILL = 0.04f;

/// How far apart the numbers of vehicles in rows next to each other are, from 0 to 1.
constexpr float OWN_STEP = 0.618034f;

/// Turns by `angle` around `axis` through `pivot`.
Transform turnedAround(const Vec3& pivot, const Vec3& axis, float angle) {
    const Quat turn = Quat::fromAxisAngle(axis, angle);
    return {.translation = pivot - rotate(turn, pivot), .rotation = turn};
}

/// Turns what runs upwards from `foot` to `head` so that it runs to `end`, and stretches it to reach that.
Transform stretched(const Vec3& foot, const Vec3& head, const Vec3& end) {
    const Vec3 rest = head - foot;
    const Vec3 way = end - foot;
    const float level = rest.x * rest.x + rest.z * rest.z;
    const float longer = std::sqrt(std::max(dot(way, way) - level, LEAST_FILL)) / rest.y;
    const Vec3 from = normalize(Vec3{rest.x, rest.y * longer, rest.z});
    const Vec3 to = normalize(way);
    const Vec3 axis = cross(from, to);
    const float sine = length(axis);
    const Quat turn = sine > 0.0f ? Quat::fromAxisAngle(axis / sine, std::atan2(sine, dot(from, to))) : Quat{};
    const Vec3 scale{1.0f, longer, 1.0f};
    return {.translation = foot - rotate(turn, scale * foot), .rotation = turn, .scale = scale};
}

/// `turned` with what is moved made `width` times as wide before, across the middle of the vehicle.
Transform widened(Transform turned, float width) {
    turned.scale = {std::abs(width) < LEAST_FILL ? std::copysign(LEAST_FILL, width) : width, 1.0f, 1.0f};
    return turned;
}

/// Whether the beacons on one side flash at `time`, which is `offset` of their period ahead.
float beaconLevel(float time, float offset) {
    const float share = std::fmod(time / BEACON_SECONDS + offset, 1.0f) * 8.0f;
    return share < 1.0f || (share >= 2.0f && share < 3.0f) ? 1.0f : 0.0f;
}

/// What `Vehicle::screenErrorFor` keeps to, in pixels.
constexpr float LEAST_SCREEN_ERROR = 1.0e-4f;
constexpr float MOST_SCREEN_ERROR = 1.0e6f;

/// How far ahead of the middle of its wing an aircraft's wing reaches, against half its span.
constexpr float WING_SHARE = 0.35f;
/// How far the halves of a fighter's tailplane turn against each other to help its ailerons.
constexpr float TAIL_ROLL = 0.35f;

/// How far `point` is from the nearest place in the box around a vehicle, or in the one around its wings.
float distanceTo(const VehicleFrame& frame, const Vec3& point) {
    const Vec3 outside{
        std::max(std::abs(point.x) - frame.m_halfWidth, 0.0f),
        std::max({point.y - frame.m_roofHeight, frame.m_bottom - point.y, 0.0f}),
        std::max({point.z - frame.m_nose, frame.m_tail - point.z, 0.0f})};
    const AircraftMeasures& aircraft = frame.m_aircraft;
    const float reach = std::max(aircraft.m_halfSpan, aircraft.m_rotorRadius);
    if (reach <= 0.0f) {
        return length(outside);
    }
    const Vec3 middle = aircraft.m_halfSpan > 0.0f ? aircraft.m_wing : aircraft.m_rotor;
    const float ahead = aircraft.m_halfSpan > 0.0f ? WING_SHARE * reach : reach;
    const Vec3 beyond{
        std::max(std::abs(point.x) - reach, 0.0f),
        point.y - middle.y,
        std::max(std::abs(point.z - middle.z) - ahead, 0.0f)};
    return std::min(length(outside), length(beyond));
}

}  // namespace

struct Vehicle::State {
    /// An entity, and what the scene was last told about it.
    struct Node {
        Render::Entity m_entity{};
        Transform m_place{};
        std::optional<Render::MeshRenderer> m_drawing;
    };

    /// How a part stands.
    struct PartState {
        float m_target = 0.0f;
        float m_open = 0.0f;
        bool m_isOff = false;
        Transform m_offPlace{};
    };

    explicit State(VehicleStore& store) : m_store(store) {
    }

    ~State() {
        clearNodes();
        m_design.reset();
        if (!m_root.m_entity.isNull()) {
            m_store.scene().destroyEntity(m_root.m_entity);
        }
        for (const Render::FadeGroupHandle group : {m_nearFade, m_farFade}) {
            if (!group.isNull()) {
                m_store.renderer().removeFadeGroup(group);
            }
        }
        m_store.table().giveBack(m_row);
        if (m_tile.has_value()) {
            m_store.scrapes().giveBack(*m_tile);
        }
    }

    State(const State&) = delete;
    State& operator=(const State&) = delete;

    [[nodiscard]] bool prepare() {
        m_row = m_store.table().takeRow();
        const std::optional<Render::Entity> root = m_store.scene().createEntity();
        m_root.m_entity = root.value_or(Render::Entity{});
        m_nearFade = m_store.renderer().addFadeGroup().value_or(Render::FadeGroupHandle{});
        m_farFade = m_store.renderer().addFadeGroup().value_or(Render::FadeGroupHandle{});
        if (m_row < 0 || !root.has_value() || m_nearFade.isNull() || m_farFade.isNull()) {
            JUNK_LOG_ERROR(TAG, "createVehicleFailed: reason=full");
            return false;
        }
        return true;
    }

    /// Every entity below the root.
    template <typename Visit>
    void visitNodes(const Visit& visit) {
        for (Node* const node : {&m_shell, &m_whole, &m_shadow, &m_beam}) {
            visit(*node);
        }
        for (Node& node : m_parts) {
            visit(node);
        }
        for (Node& node : m_wheels) {
            visit(node);
        }
        for (Node& node : m_hubs) {
            visit(node);
        }
    }

    void clearNodes() {
        visitNodes([&](Node& node) {
            if (!node.m_entity.isNull()) {
                m_store.scene().destroyEntity(node.m_entity);
            }
            node = {};
        });
    }

    /// What the part at `index` goes along with while it is on the vehicle.
    [[nodiscard]] Render::Entity carrierOf(std::size_t index) const {
        const Part carrier = m_design->rig().m_parts[index].m_carrier;
        return carrier == Part::BODY ? m_root.m_entity : m_parts[static_cast<std::size_t>(carrier)].m_entity;
    }

    [[nodiscard]] bool addNode(Node& node) {
        return addNode(node, m_root.m_entity);
    }

    [[nodiscard]] bool addNode(Node& node, Render::Entity parent) {
        const std::optional<Render::Entity> entity = m_store.scene().createEntity({}, parent);
        node.m_entity = entity.value_or(Render::Entity{});
        return entity.has_value();
    }

    [[nodiscard]] bool addNodes() {
        clearNodes();
        const VehicleFrame& frame = m_design->frame();
        bool added = addNode(m_shell) && addNode(m_whole) && addNode(m_shadow) && addNode(m_beam);
        for (std::size_t part = 0; part < PART_COUNT; ++part) {
            added =
                added && (m_design->part(static_cast<Part>(part)).isNull() || addNode(m_parts[part], carrierOf(part)));
        }
        for (std::size_t wheel = 0; wheel < 2 * frame.m_axleCount; ++wheel) {
            if (frame.hasWheel(wheel / 2, wheel % 2 == 0)) {
                const Part leg = m_design->rig().legOf(wheel / 2, wheel % 2 == 0);
                const Render::Entity carrier =
                    leg == Part::BODY ? m_root.m_entity : m_parts[static_cast<std::size_t>(leg)].m_entity;
                added = added && addNode(m_wheels[2 * wheel], carrier) && addNode(m_hubs[wheel], carrier);
                added = added && (!frame.m_axles[wheel / 2].m_isTwin || addNode(m_wheels[2 * wheel + 1], carrier));
            }
        }
        if (!added) {
            JUNK_LOG_ERROR(TAG, "showFailed: reason=entities");
            return false;
        }
        const float bottom = isAircraft(frame.m_style) ? frame.m_sill : frame.m_bottom;
        const Vec3 half{frame.m_halfWidth, 0.5f * (frame.m_roofHeight - bottom), 0.5f * (frame.m_nose - frame.m_tail)};
        move(m_shadow, {.translation = {0.0f, bottom + half.y, 0.5f * (frame.m_nose + frame.m_tail)}});
        const Quat ahead =
            Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, PI) * Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -BEAM_DIP);
        move(m_beam, {.translation = {0.0f, m_design->rig().m_headLamp.y, frame.m_nose + 0.02f}, .rotation = ahead});
        m_beamLevel = 0.0f;
        return m_store.scene().setComponent(
            m_shadow.m_entity,
            Render::Occluder{
                .shape = Render::OccluderShape::BOX,
                .halfExtents = half * Vec3{0.92f, 0.86f, 0.95f},
                .strength = OCCLUDER_STRENGTH,
                .rangeScale = OCCLUDER_RANGE,
                .blobShadow = m_store.castsBlob()});
    }

    [[nodiscard]] bool show(const VehicleRecipe& recipe) {
        const std::shared_ptr<const VehicleDesign> design = m_store.design(recipe);
        if (design == nullptr) {
            return false;
        }
        m_recipe = recipe;
        if (design != m_design) {
            clearNodes();
            m_design = design;
            m_damage.emplace(design->frame(), design->rig());
            for (PartState& part : m_states) {
                part.m_isOff = false;
            }
            m_isBent = true;
            if (!addNodes()) {
                return false;
            }
        }
        return writeLook();
    }

    [[nodiscard]] bool write(std::uint32_t column, const std::vector<Vec4>& values) {
        std::vector<HalfTexel> texels;
        texels.reserve(values.size());
        for (const Vec4& value : values) {
            texels.push_back(halfTexel(value));
        }
        return m_store.table().write(m_row, column, texels);
    }

    [[nodiscard]] bool writeLook() {
        const float own = static_cast<float>(m_row) * OWN_STEP;
        return write(0, lookOf(m_recipe, m_design->frame(), m_lamps, own - std::floor(own)));
    }

    /// Tells the shaders what crashes did since they last heard of it.
    void writeDamage() {
        if (std::exchange(m_isBent, false)) {
            std::ignore = write(LookColumns::LATTICE, bendsOf(m_damage->dents()));
        }
        ScrapeMap& scrapes = m_damage->scrapes();
        if (m_tile.has_value() && !scrapes.isScraped()) {
            m_store.scrapes().giveBack(*std::exchange(m_tile, std::nullopt));
        }
        if (!m_tile.has_value() && scrapes.isScraped()) {
            m_tile = m_store.scrapes().takeTile();
            if (m_tile.has_value()) {
                std::ignore = m_store.scrapes().write(*m_tile, scrapes, {0, 0, ScrapeMap::WIDTH, ScrapeMap::HEIGHT});
                std::ignore = scrapes.takeChanges();
            }
        }
        if (m_tile.has_value()) {
            if (const std::optional<ScrapeArea> changes = scrapes.takeChanges(); changes.has_value()) {
                std::ignore = m_store.scrapes().write(*m_tile, scrapes, *changes);
            }
        }
    }

    void move(Node& node, const Transform& place) {
        if (!node.m_entity.isNull() && node.m_place != place) {
            node.m_place = place;
            m_store.scene().setLocalTransform(node.m_entity, place);
        }
    }

    /// What dents and scratches show on: all that is part of the body, but no wheel and no sail.
    enum class Kind { BODY, WHEEL, SWINGING };

    /// Draws `mesh` at `node`, or nothing for a null one.
    void draw(Node& node, Render::MeshHandle mesh, Render::FadeGroupHandle fade, Kind kind = Kind::BODY) {
        if (node.m_entity.isNull()) {
            return;
        }
        if (mesh.isNull()) {
            if (node.m_drawing.has_value()) {
                m_store.scene().removeComponent<Render::MeshRenderer>(node.m_entity);
                node.m_drawing.reset();
            }
            return;
        }
        const bool isBody = kind == Kind::BODY;
        const bool isWheel = kind == Kind::WHEEL;
        const bool isDented = isBody && m_damage->dents().isDented();
        const float tile = isBody && m_tile.has_value() ? static_cast<float>(*m_tile + 1) : 0.0f;
        const Render::MeshRenderer drawing{
            .mesh = mesh,
            .material = {},
            .fadeGroup = fade,
            .lightmapRegion = {static_cast<float>(m_row), isDented ? 1.0f : 0.0f, isWheel ? 1.0f : 0.0f, tile}};
        if (node.m_drawing != drawing) {
            m_store.scene().setComponent(node.m_entity, drawing);
            node.m_drawing = drawing;
        }
    }

    void castBeam(float level) {
        if (level == m_beamLevel) {
            return;
        }
        m_beamLevel = level;
        if (level <= 0.0f) {
            m_store.scene().removeComponent<Render::Light>(m_beam.m_entity);
            return;
        }
        m_store.scene().setComponent(
            m_beam.m_entity,
            Render::Light{
                .type = Render::LightType::SPOT,
                .color = BEAM_COLOUR,
                .intensity = BEAM_INTENSITY * level,
                .range = BEAM_RANGE,
                .innerConeAngleRadians = BEAM_INNER,
                .outerConeAngleRadians = BEAM_OUTER});
    }

    void advanceLamps(float seconds) {
        m_time = std::fmod(m_time + seconds, BLINK_SECONDS * BEACON_SECONDS * 100.0f);
        const float blink = std::fmod(m_time, BLINK_SECONDS) < BLINK_SECONDS * BLINK_SHARE ? 1.0f : 0.0f;
        const LampLevels wanted{
            .m_head = m_lights.m_head,
            .m_tail = m_lights.m_head > 0.0f ? TAIL_LEVEL : 0.0f,
            .m_brake = m_lights.m_brake ? 1.0f : 0.0f,
            .m_reverse = m_lights.m_reverse ? 1.0f : 0.0f,
            .m_left = m_lights.m_left ? blink : 0.0f,
            .m_right = m_lights.m_right ? blink : 0.0f,
            .m_beaconLeft = m_lights.m_beacons ? beaconLevel(m_time, 0.0f) : 0.0f,
            .m_beaconRight = m_lights.m_beacons ? beaconLevel(m_time, 0.5f) : 0.0f,
            .m_work = m_lights.m_work ? 1.0f : 0.0f};
        const float share = 1.0f - std::exp(-seconds * LAMP_RATE);
        bool hasChanged = false;
        for (float LampLevels::*const lamp :
             {&LampLevels::m_head,
              &LampLevels::m_tail,
              &LampLevels::m_brake,
              &LampLevels::m_reverse,
              &LampLevels::m_left,
              &LampLevels::m_right,
              &LampLevels::m_beaconLeft,
              &LampLevels::m_beaconRight,
              &LampLevels::m_work}) {
            const float away = wanted.*lamp - m_lamps.*lamp;
            if (away != 0.0f) {
                m_lamps.*lamp = std::abs(away) < LAMP_STEP ? wanted.*lamp : m_lamps.*lamp + away * share;
                hasChanged = true;
            }
        }
        if (hasChanged) {
            std::ignore = writeLook();
        }
        castBeam(m_lights.m_castsBeam ? m_lamps.m_head : 0.0f);
    }

    /// How an oar stands, or a paddle, which has one blade at each side.
    [[nodiscard]] static Transform swungOar(const RigPart& rig, const OarPlace& oar, float side) {
        const Quat turn = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, side * oar.m_sweep) *
                          Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, -side * oar.m_dip) *
                          Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, oar.m_feather);
        return {
            .translation = rig.m_pivot - rotate(turn, rig.m_pivot) + Vec3{0.0f, oar.m_lift, 0.0f}, .rotation = turn};
    }

    /// How much farther up than at rest the wheel of the axle `axle` is, at the left or the right.
    [[nodiscard]] float compressionOf(std::size_t axle, bool isLeft, const VehiclePlace& place) const {
        return place.m_wheels[wheelIndex(axle, isLeft)].m_middle.y - m_design->frame().wheelMiddle(axle, isLeft).y;
    }

    /// The same for the parts of an aircraft.
    [[nodiscard]] std::optional<Transform> movedInFlight(Part part, const VehiclePlace& place) const {
        const RigPart& own = m_design->rig()[part];
        const AircraftPlace& at = place.m_aircraft;
        const auto turned = [&](float angle) { return turnedAround(own.m_pivot, own.m_axis, angle); };
        const auto fold = [&](std::size_t axle, bool isLeft) {
            const float share = std::clamp(at.m_fold, 0.0f, 1.0f);
            const float eased = share * share * (3.0f - 2.0f * share);
            Transform folded = turned(eased * own.m_widest);
            folded.translation.y += (1.0f - share) * compressionOf(axle, isLeft, place);
            return folded;
        };
        const float rolling = isFighter(m_design->frame().m_style) ? TAIL_ROLL * at.m_ailerons : 0.0f;
        switch (part) {
            case Part::PROPELLER:
                return turned(at.m_propellers[0].m_turned);
            case Part::PROPELLER_RIGHT:
                return turned(at.m_propellers[1].m_turned);
            case Part::ROTOR: {
                const Quat lean = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, at.m_lean) *
                                  Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, -at.m_leanLeft);
                const Quat turn = lean * Quat::fromAxisAngle(own.m_axis, at.m_rotor.m_turned);
                return Transform{.translation = own.m_pivot - rotate(turn, own.m_pivot), .rotation = turn};
            }
            case Part::ROTOR_BLADES:
                return Transform{};
            case Part::TAIL_ROTOR:
                return turned(at.m_tailRotor.m_turned);
            case Part::RUDDER:
            case Part::RUDDER_RIGHT:
                return turned(-at.m_rudder * own.m_widest);
            case Part::AILERON_LEFT:
                return turned(-at.m_ailerons * own.m_widest);
            case Part::AILERON_RIGHT:
                return turned(at.m_ailerons * own.m_widest);
            case Part::ELEVATOR_LEFT:
                return turned(-std::clamp(at.m_elevators + rolling, -1.0f, 1.0f) * own.m_widest);
            case Part::ELEVATOR_RIGHT:
                return turned(-std::clamp(at.m_elevators - rolling, -1.0f, 1.0f) * own.m_widest);
            case Part::FLAP_LEFT:
            case Part::FLAP_RIGHT: {
                Transform out = turned(at.m_flaps * own.m_widest);
                out.translation += own.m_slide * at.m_flaps;
                return out;
            }
            case Part::GEAR_FRONT:
                return fold(0, true);
            case Part::GEAR_LEFT:
                return fold(1, true);
            case Part::GEAR_RIGHT:
                return fold(1, false);
            case Part::GEAR_DOOR_LEFT:
            case Part::GEAR_DOOR_RIGHT:
                return turned(std::clamp(at.m_fold, 0.0f, 1.0f) * own.m_widest);
            default:
                return std::nullopt;
        }
    }

    /// Where `part` is while the vehicle is at `place`; nothing for one that stays where it is.
    [[nodiscard]] std::optional<Transform> movedTo(Part part, const VehiclePlace& place) const {
        const VehicleRig& rig = m_design->rig();
        const RigPart& own = rig[part];
        const BoatPlace& boat = place.m_boat;
        if (isAircraft(m_design->frame().m_style)) {
            return movedInFlight(part, place);
        }
        switch (part) {
            case Part::STEERING_WHEEL: {
                if (rig[Part::RUDDER_RIGHT].m_isThere) {
                    const RigPart& rudder = rig[Part::RUDDER];
                    const Transform turned = turnedAround(rudder.m_pivot, rudder.m_axis, -boat.m_steer);
                    return Transform{
                        .translation = turned.translation + rotate(turned.rotation, own.m_pivot) - own.m_pivot};
                }
                const bool isBoat = m_design->frame().m_axleCount == 0;
                const float steer = isBoat ? boat.m_steer : place.m_wheels[0].m_steer;
                const float angle = std::clamp(steer * rig.m_steeringRatio, -own.m_widest, own.m_widest);
                return turnedAround(own.m_pivot, own.m_axis, angle);
            }
            case Part::CRANKS:
                return turnedAround(own.m_pivot, own.m_axis, m_pedalled);
            case Part::OUTBOARD:
            case Part::RUDDER:
            case Part::RUDDER_RIGHT:
                return turnedAround(own.m_pivot, own.m_axis, std::clamp(-boat.m_steer, -own.m_widest, own.m_widest));
            case Part::PROPELLER:
                return turnedAround(own.m_pivot, own.m_axis, boat.m_propeller);
            case Part::OAR_LEFT:
                return swungOar(own, boat.m_oars[0], 1.0f);
            case Part::OAR_RIGHT:
                return swungOar(own, boat.m_oars[1], -1.0f);
            case Part::BOOM:
                return turnedAround(own.m_pivot, own.m_axis, -boat.m_boom);
            case Part::MAINSAIL:
                return widened({}, boat.m_mainFill);
            case Part::JIB:
                return widened(turnedAround(own.m_pivot, own.m_axis, -boat.m_jib), boat.m_jibFill);
            case Part::MAINSHEET: {
                const RigPart& boom = rig[Part::BOOM];
                const Transform out = turnedAround(boom.m_pivot, boom.m_axis, -boat.m_boom);
                return stretched(own.m_pivot, rig.m_sheetHead, Junk::Core::transformPoint(out, rig.m_sheetHead));
            }
            default:
                return std::nullopt;
        }
    }

    /// Finds out which blades turn so fast that they blur. Those that came off do not.
    void blurBlades(const AircraftPlace& place) {
        const auto blur = [&](Part part, const SpinPlace& spin) {
            const auto index = static_cast<std::size_t>(part);
            m_isBlurred[index] = spin.m_isFast && !m_states[index].m_isOff;
        };
        blur(Part::PROPELLER, place.m_propellers[0]);
        blur(Part::PROPELLER_RIGHT, place.m_propellers[1]);
        blur(Part::ROTOR_BLADES, place.m_rotor);
        blur(Part::TAIL_ROTOR, place.m_tailRotor);
    }

    /// Moves every part, and tells whether all of them are where they are on a vehicle at rest.
    [[nodiscard]] bool advanceParts(float seconds, const VehiclePlace& place) {
        bool isShut = true;
        m_isUncovered = false;
        const auto openAt = [&](Part part) {
            isShut = false;
            m_isUncovered = m_isUncovered || VehicleRig::isCover(part);
        };
        for (std::size_t index = 0; index < PART_COUNT; ++index) {
            const auto part = static_cast<Part>(index);
            PartState& state = m_states[index];
            const RigPart& rig = m_design->rig()[part];
            if (state.m_isOff) {
                move(m_parts[index], state.m_offPlace);
                openAt(part);
                continue;
            }
            if (const std::optional<Transform> moved = movedTo(part, place); moved.has_value()) {
                move(m_parts[index], *moved);
                continue;
            }
            if (const float sag = m_damage->sagOf(part); sag != 0.0f) {
                const Vec3 end{
                    std::copysign(HELD_AT * m_design->frame().m_halfWidth, -sag), rig.m_pivot.y, rig.m_pivot.z};
                move(m_parts[index], turnedAround(end, {0.0f, 0.0f, 1.0f}, -sag));
                openAt(part);
                continue;
            }
            const float step = seconds / OPENING_SECONDS;
            state.m_open += std::clamp(state.m_target - state.m_open, -step, step);
            const float eased = state.m_open * state.m_open * (3.0f - 2.0f * state.m_open);
            const float open = std::max(eased, m_damage->gapeOf(part));
            Transform opened = turnedAround(rig.m_pivot, rig.m_axis, open * rig.m_widest);
            opened.translation += rig.m_slide * open;
            move(m_parts[index], opened);
            if (open > 0.0f) {
                openAt(part);
            }
        }
        return isShut;
    }

    /// Turns the cranks along with the last axle while that rolls forwards.
    void pedal(const VehiclePlace& place) {
        if (m_design->frame().m_axleCount == 0) {
            return;
        }
        const float roll = place.m_wheels[wheelIndex(m_design->frame().m_axleCount - 1, true)].m_roll;
        const float turned = std::remainder(roll - std::exchange(m_rolled, roll), 2.0f * PI);
        m_pedalled = std::fmod(m_pedalled + std::max(turned, 0.0f) / CRANK_RATIO, 2.0f * PI);
    }

    /// Where the wheel at `wheel` and what is behind it are, before the wheel rolls.
    [[nodiscard]] std::array<Transform, 2> hang(std::size_t wheel, const Vec3& middle, float steer) const {
        const HubRig& hub = m_design->rig().m_hubs[wheel < 2 ? 0 : 1];
        const Vec3 rest = m_design->frame().wheelMiddle(wheel / 2, wheel % 2 == 0);
        const Quat upright = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, steer);
        if (hub.m_kind == HubKind::FORK) {
            const RigPart& bars = m_design->rig()[Part::STEERING_WHEEL];
            const Vec3 slid = rest + bars.m_axis * ((middle.y - rest.y) / bars.m_axis.y);
            const Transform turned = turnedAround(bars.m_pivot, bars.m_axis, steer);
            const Transform place{
                .translation = turned.translation + rotate(turned.rotation, slid), .rotation = turned.rotation};
            return {place, place};
        }
        if (hub.m_kind == HubKind::ARM) {
            const Vec3 hinge = hub.m_hinge * Vec3{wheel % 2 == 0 ? 1.0f : -1.0f, 1.0f, 1.0f};
            const Vec3 from = normalize(rest - hinge);
            const Vec3 to = normalize(middle - hinge);
            const Vec3 axis = cross(from, to);
            const float sine = length(axis);
            const Quat swung = sine > 0.0f ? Quat::fromAxisAngle(axis / sine, std::atan2(sine, dot(from, to))) : Quat{};
            return {
                Transform{.translation = middle, .rotation = upright},
                Transform{.translation = middle, .rotation = swung}};
        }
        const Transform place{.translation = middle, .rotation = upright};
        return {place, place};
    }

    void placeWheels(const VehiclePlace& place) {
        const VehicleFrame& frame = m_design->frame();
        for (std::size_t wheel = 0; wheel < 2 * frame.m_axleCount; ++wheel) {
            if (!frame.hasWheel(wheel / 2, wheel % 2 == 0)) {
                continue;
            }
            const WheelPlace& at = place.m_wheels[wheel];
            const bool isLeft = wheel % 2 == 0;
            const WheelBend& bend = m_damage->bendOf(wheel);
            const bool isOnLeg = m_design->rig().legOf(wheel / 2, isLeft) != Part::BODY;
            const Vec3 bent = isOnLeg
                                  ? frame.wheelMiddle(wheel / 2, isLeft)
                                  : at.m_middle + m_damage->dents().at(at.m_middle).m_shift * Vec3{1.0f, 0.0f, 1.0f};
            const auto [hung, hub] = hang(wheel, bent, at.m_steer + bend.m_toe);
            const Quat camber = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, -bend.m_camber);
            const Quat steer = hung.rotation * camber;
            const Quat about = isLeft ? Quat{} : Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, PI);
            const Quat roll = steer * Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, at.m_roll) * about;
            const bool isTwin = frame.m_axles[wheel / 2].m_isTwin;
            const Vec3 offset{isTwin ? m_design->twinOffset() : 0.0f, 0.0f, 0.0f};
            const Vec3& middle = hung.translation;
            move(m_wheels[2 * wheel], {.translation = middle + rotate(steer, offset), .rotation = roll});
            move(m_wheels[2 * wheel + 1], {.translation = middle - rotate(steer, offset), .rotation = roll});
            move(m_hubs[wheel], {.translation = hub.translation, .rotation = hub.rotation * camber * about});
        }
    }

    /// Draws what `m_errors` and `wholeError`, the pixels that the whole vehicle in one mesh is off by, call for.
    void choose(float wholeError, bool isShut) {
        const Render::LodSettings& settings = m_store.renderer().lodSettings();
        const std::array kinds{0.0f, wholeError};
        const Render::LodChoice choice = Render::selectLod(kinds, settings);
        const float far = choice.m_level == 0 ? 0.0f : choice.m_coverage;
        const std::size_t suits = Render::selectLod(m_errors, settings).m_level;
        m_level = far > 0.0f ? suits : std::min(suits, FIRST_WHOLE_LEVEL - 1);
        const bool isFading = far > 0.0f && far < 1.0f;
        if (isFading) {
            const Render::FadeSplit split = Render::splitFadeRange({}, far);
            m_store.renderer().setFadeRange(m_farFade, split.m_first);
            m_store.renderer().setFadeRange(m_nearFade, split.m_second);
        }
        const Render::FadeGroupHandle nearFade = isFading ? m_nearFade : Render::FadeGroupHandle{};
        const Render::FadeGroupHandle farFade = isFading ? m_farFade : Render::FadeGroupHandle{};
        const bool isNear = far < 1.0f;
        draw(m_shell, isNear && isShut ? m_design->closed() : Render::MeshHandle{}, nearFade);
        draw(m_whole, far > 0.0f ? m_design->whole() : Render::MeshHandle{}, farFade);
        for (std::size_t index = 0; index < PART_COUNT; ++index) {
            const auto part = static_cast<Part>(index);
            if (VehicleRig::isSwinging(part)) {
                const Render::MeshHandle disc = m_isBlurred[index] ? m_design->disc(part) : Render::MeshHandle{};
                draw(m_parts[index], disc.isNull() ? m_design->part(part) : disc, {}, Kind::SWINGING);
                continue;
            }
            const bool isInSight = VehicleRig::isCovered(part) ? m_isUncovered : !isShut;
            const bool isDrawn = isNear && (isInSight || m_design->rig().isMoving(part));
            draw(m_parts[index], isDrawn ? m_design->part(part) : Render::MeshHandle{}, nearFade);
        }
        const bool hasWheels =
            m_errors[FIRST_LEVEL_WITHOUT_WHEELS] > settings.m_maxScreenError * (1.0f - settings.m_fadeBand);
        for (std::size_t wheel = 0; wheel < MOST_WHEELS; ++wheel) {
            const Render::MeshHandle turning = hasWheels ? m_design->wheel(wheel / 2) : Render::MeshHandle{};
            draw(m_wheels[2 * wheel], turning, {}, Kind::WHEEL);
            draw(m_wheels[2 * wheel + 1], turning, {}, Kind::WHEEL);
            draw(m_hubs[wheel], isNear ? m_design->hub(wheel / 2) : Render::MeshHandle{}, nearFade, Kind::WHEEL);
        }
    }

    VehicleStore& m_store;
    VehicleRecipe m_recipe{};
    std::shared_ptr<const VehicleDesign> m_design;
    std::optional<VehicleDamage> m_damage;
    std::int32_t m_row = -1;
    /// Where the scratches are in the atlas, from the first one on.
    std::optional<std::uint32_t> m_tile;
    /// Whether what is under the bonnet is seen.
    bool m_isUncovered = false;
    /// Whether the shaders have yet to hear how it is bent.
    bool m_isBent = true;
    Render::FadeGroupHandle m_nearFade{};
    Render::FadeGroupHandle m_farFade{};

    Node m_root{};
    /// All parts at rest, drawn at once.
    Node m_shell{};
    Node m_whole{};
    Node m_shadow{};
    /// Where the light of the head lamps comes from.
    Node m_beam{};
    /// How brightly the beam shines, from 0 to 1.
    float m_beamLevel = 0.0f;
    std::array<Node, PART_COUNT> m_parts{};
    /// Two for each wheel, of which the second is only there for twin tyres.
    std::array<Node, 2 * MOST_WHEELS> m_wheels{};
    std::array<Node, MOST_WHEELS> m_hubs{};

    /// How many pixels each level of detail is off by, and the one that is drawn.
    std::array<float, LEVEL_COUNT> m_errors{};
    std::size_t m_level = 0;

    std::array<PartState, PART_COUNT> m_states{};
    std::array<bool, PART_COUNT> m_isBlurred{};
    /// How far the last axle had rolled when the cranks last turned, and how far they have turned.
    float m_rolled = 0.0f;
    float m_pedalled = 0.0f;
    VehicleLights m_lights{};
    LampLevels m_lamps{};
    float m_time = 0.0f;
};

Vehicle::Vehicle(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

Vehicle::~Vehicle() = default;

std::unique_ptr<Vehicle> Vehicle::create(VehicleStore& store) {
    auto state = std::make_unique<State>(store);
    return state->prepare() ? std::unique_ptr<Vehicle>(new Vehicle(std::move(state))) : nullptr;
}

bool Vehicle::show(const VehicleRecipe& recipe) {
    return m_state->show(recipe);
}

void Vehicle::open(Part part, float share) {
    m_state->m_states[static_cast<std::size_t>(part)].m_target = std::clamp(share, 0.0f, 1.0f);
}

void Vehicle::setLights(const VehicleLights& lights) {
    m_state->m_lights = lights;
}

PartSet Vehicle::hit(const Blow& blow) {
    m_state->m_isBent = true;
    return m_state->m_damage->hit(blow);
}

void Vehicle::scrape(const Scrape& scrape) {
    m_state->m_damage->scrape(scrape);
}

void Vehicle::wearEngine(float harm) {
    m_state->m_damage->wearEngine(harm);
}

void Vehicle::takeOff(Part part) {
    const auto index = static_cast<std::size_t>(part);
    State::Node& node = m_state->m_parts[index];
    if (m_state->m_states[index].m_isOff || node.m_entity.isNull()) {
        return;
    }
    m_state->m_states[index].m_isOff = true;
    m_state->m_damage->tearOff(part);
    m_state->m_states[index].m_offPlace = m_state->m_root.m_place;
    m_state->m_store.scene().setParent(node.m_entity, {});
}

void Vehicle::placeOff(Part part, const Transform& place) {
    m_state->m_states[static_cast<std::size_t>(part)].m_offPlace = place;
}

bool Vehicle::isOff(Part part) const noexcept {
    return m_state->m_states[static_cast<std::size_t>(part)].m_isOff;
}

void Vehicle::repair() {
    m_state->m_damage->repair();
    m_state->m_isBent = true;
    for (std::size_t index = 0; index < PART_COUNT; ++index) {
        if (std::exchange(m_state->m_states[index].m_isOff, false)) {
            m_state->m_store.scene().setParent(m_state->m_parts[index].m_entity, m_state->carrierOf(index));
        }
    }
}

void Vehicle::update(float seconds, const VehiclePlace& place, const Vec3& viewer, float pixelsPerMetre) {
    State& state = *m_state;
    state.move(state.m_root, place.m_body);
    state.advanceLamps(seconds);
    state.writeDamage();
    state.pedal(place);
    state.blurBlades(place.m_aircraft);
    const bool isShut = state.advanceParts(seconds, place);
    state.placeWheels(place);
    const Vec3 seen = rotate(conjugate(place.m_body.rotation), viewer - place.m_body.translation);
    const float distance = distanceTo(state.m_design->frame(), seen);
    const auto pixelsOf = [&](float error) {
        return Render::projectedError({.m_pixelsPerUnit = pixelsPerMetre}, error, distance);
    };
    std::ranges::transform(levelErrorsOf(state.m_recipe.m_body), state.m_errors.begin(), pixelsOf);
    state.choose(isShut ? state.m_errors[FIRST_WHOLE_LEVEL] : pixelsOf(OPEN_ERROR), isShut);
}

const VehicleRecipe& Vehicle::recipe() const noexcept {
    return m_state->m_recipe;
}

const VehicleFrame& Vehicle::frame() const noexcept {
    return m_state->m_design->frame();
}

const VehicleRig& Vehicle::rig() const noexcept {
    return m_state->m_design->rig();
}

const VehicleDamage& Vehicle::damage() const noexcept {
    return *m_state->m_damage;
}

const Junk::Core::Aabb& Vehicle::boundsOf(Part part) const noexcept {
    return m_state->m_design->boundsOf(part);
}

const Transform& Vehicle::placeOf(Part part) const noexcept {
    return m_state->m_parts[static_cast<std::size_t>(part)].m_place;
}

std::array<std::size_t, LEVEL_COUNT> Vehicle::triangles() const noexcept {
    std::array<std::size_t, LEVEL_COUNT> triangles = m_state->m_design->triangles();
    if (m_state->m_isUncovered) {
        std::ranges::transform(triangles, m_state->m_design->coveredTriangles(), triangles.begin(), std::plus{});
    }
    return triangles;
}

std::size_t Vehicle::level() const noexcept {
    return m_state->m_level;
}

float Vehicle::screenErrorFor(std::size_t level) const noexcept {
    const std::array<float, LEVEL_COUNT>& errors = m_state->m_errors;
    const float finer = level == 0 ? 0.25f * errors[1] : errors[level];
    const float coarser = level + 1 < LEVEL_COUNT ? errors[level + 1] : 4.0f * errors[level];
    return std::clamp(std::sqrt(finer * coarser), LEAST_SCREEN_ERROR, MOST_SCREEN_ERROR);
}

}  // namespace MakersDozen::Vehicles
