#include "AircraftPlan.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <span>
#include <utility>
#include <vector>

#include "Junk/Core/Aabb.h"
#include "SmallParts.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Aabb;
using Junk::Core::Vec3;

namespace {

/// How much of its usual measure each number of a recipe changes at most.
/// How far the doors of a front leg swing.
constexpr float DOOR_FOLD = 1.48f;
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr float LENGTH_RANGE = 0.10f;
constexpr float WIDTH_RANGE = 0.07f;
constexpr float SPAN_RANGE = 0.12f;
constexpr float FIN_RANGE = 0.16f;
constexpr float WHEEL_RANGE = 0.12f;
constexpr float CLEARANCE_RANGE = 0.16f;
/// How much farther back the tip of a wing is for each metre of its span, at most.
constexpr float SWEEP_RANGE = 0.16f;
constexpr std::size_t PATCHES_ALONG = 9;
constexpr std::size_t PATCHES_AROUND = 2;
constexpr std::size_t TIP_PATCHES_ALONG = 4;
/// How far above still water the floats below the tips of a wing are.
constexpr float TIP_CLEARANCE = 0.05f;

/// The weight that the recipe's length and width give an aircraft that usually weighs `load`.
float loadOf(const VehicleRecipe& recipe, float load) {
    return load * (1.0f + LENGTH_RANGE * recipe.m_length) * (1.0f + 1.5f * WIDTH_RANGE * recipe.m_width);
}

/// A cut across a fuselage: how wide it is, the heights of its top, of its widest place and of its underside, and the
/// exponents of its outline above and below.
struct Cut {
    float m_station = 0.0f;
    float m_halfWidth = 0.0f;
    float m_top = 0.0f;
    float m_waist = 0.0f;
    float m_foot = 0.0f;
    float m_upper = 2.0f;
    float m_lower = 2.0f;
};

/// A cut across a wing or a fin.
struct Rib {
    float m_aside = 0.0f;
    float m_height = 0.0f;
    float m_station = 0.0f;
    float m_chord = 1.0f;
    float m_thick = 0.12f;
    float m_twist = 0.0f;
};

/// Lays an aircraft out from tables.
class Drawing final {
public:
    Drawing(const VehicleRecipe& recipe, float nose, float length) :
            m_recipe(recipe), m_wide(1.0f + WIDTH_RANGE * recipe.m_width) {
        m_stations = {.m_nose = nose, .m_longer = LENGTH_RANGE * recipe.m_length * length, .m_to = length};
        m_stations.m_nose += 0.5f * m_stations.m_longer;
    }

    /// Has all that is longer or shorter than usual between two stations.
    void stretchBetween(float from, float to, float share = 1.0f) {
        m_stations.m_nose -= 0.5f * m_stations.m_longer;
        m_stations.m_from = from;
        m_stations.m_to = to;
        m_stations.m_longer *= share;
        m_stations.m_nose += 0.5f * m_stations.m_longer;
    }

    [[nodiscard]] Stations& stations() noexcept {
        return m_stations;
    }

    [[nodiscard]] float wide() const noexcept {
        return m_wide;
    }

    [[nodiscard]] Vec3 at(float aside, float height, float station) const {
        return m_stations.at(aside, height, station);
    }

    /// The fuselage through `cuts`, whose tips are `noseHeight` and `tailHeight` high and rounded over these lengths. A
    /// wider one also grows from the height `axis` upwards and downwards, and what `tail` makes from then on with it.
    [[nodiscard]] Fuselage fuselage(
        std::span<const Cut> cuts,
        float noseHeight,
        float noseLength,
        float tailHeight,
        float tailLength,
        float axis) {
        m_axis = axis;
        const auto curveOf = [&](const auto& value) {
            std::vector<Curve::Knot> knots;
            for (auto cut = cuts.rbegin(); cut != cuts.rend(); ++cut) {
                knots.push_back({m_stations.along(cut->m_station), value(*cut)});
            }
            return Curve(knots);
        };
        const auto heightOf = [&](float Cut::*height) {
            return curveOf([&](const Cut& cut) { return m_stations.m_lift + axis + (cut.*height - axis) * m_wide; });
        };
        return Fuselage(
            {.m_halfWidth = curveOf([&](const Cut& cut) { return cut.m_halfWidth * m_wide; }),
             .m_top = heightOf(&Cut::m_top),
             .m_waist = heightOf(&Cut::m_waist),
             .m_foot = heightOf(&Cut::m_foot),
             .m_upper = curveOf([](const Cut& cut) { return cut.m_upper; }),
             .m_lower = curveOf([](const Cut& cut) { return cut.m_lower; }),
             .m_tail =
                 {m_stations.along(cuts.back().m_station),
                  m_stations.m_lift + axis + (tailHeight - axis) * m_wide,
                  tailLength},
             .m_nose = {
                 m_stations.along(cuts.front().m_station),
                 m_stations.m_lift + axis + (noseHeight - axis) * m_wide,
                 noseLength}});
    }

    /// The left wing through `ribs`, spread and swept as the recipe has it.
    [[nodiscard]] Wing wing(std::initializer_list<Rib> ribs, float camber) const {
        const float root = ribs.begin()->m_aside;
        const float spread = 1.0f + SPAN_RANGE * m_recipe.m_wingSpan;
        return wingOf(ribs, camber, [&](const Rib& rib) {
            const float beyond = (rib.m_aside - root) * spread;
            return Vec3{
                root * m_wide + beyond, rib.m_height, rib.m_station + SWEEP_RANGE * m_recipe.m_wingSweep * beyond};
        });
    }

    /// A tailplane or a fin through `ribs`, as large as the recipe has it against its first rib.
    [[nodiscard]] Wing tail(std::initializer_list<Rib> ribs) const {
        return tail(ribs, *ribs.begin());
    }

    /// A tailplane through `ribs` on a fin whose first rib is `fin`.
    [[nodiscard]] Wing tail(std::initializer_list<Rib> ribs, const Rib& fin) const {
        const float middle = ribs.begin()->m_aside;
        const float size = 1.0f + FIN_RANGE * m_recipe.m_finSize;
        const float root = m_axis + (fin.m_height - m_axis) * m_wide;
        return wingOf(ribs, 0.0f, [&](const Rib& rib) {
            return Vec3{
                middle + (rib.m_aside - middle) * size,
                root + (rib.m_height - fin.m_height) * size,
                fin.m_station + (rib.m_station - fin.m_station) * size};
        });
    }

    /// Sets the measures of `frame` that all aircraft have in common.
    void frame(VehicleFrame& frame, const Fuselage& fuselage, float softness, float load) const {
        const FuselageLines& lines = fuselage.lines();
        frame.m_style = m_recipe.m_body;
        frame.m_rear = RearKind::TAILGATE;
        frame.m_doorsPerSide = 0;
        frame.m_axleCount = 0;
        frame.m_softness = softness;
        frame.m_flare = 0.0f;
        frame.m_nose = lines.m_nose.m_along;
        frame.m_tail = lines.m_tail.m_along;
        frame.m_hullTail = frame.m_tail;
        frame.m_halfWidth = 0.0f;
        frame.m_roofHeight = -1.0e3f;
        frame.m_sill = 1.0e3f;
        for (const float along : evenly(frame.m_tail, frame.m_nose, 30)) {
            frame.m_halfWidth = std::max(frame.m_halfWidth, lines.m_halfWidth.at(along));
            frame.m_roofHeight = std::max(frame.m_roofHeight, lines.m_top.at(along));
            frame.m_sill = std::min(frame.m_sill, lines.m_foot.at(along));
        }
        for (std::size_t index = 0; index < FUSELAGE_SLICES; ++index) {
            const float share = static_cast<float>(index) / static_cast<float>(FUSELAGE_SLICES - 1);
            const float along = std::lerp(frame.m_tail, frame.m_nose, share);
            frame.m_aircraft.m_slices[index] = {
                .m_along = along,
                .m_halfWidth = fuselage.at(0.0f, along).x,
                .m_low = fuselage.at(-0.25f, along).y,
                .m_high = fuselage.at(0.25f, along).y};
        }
        frame.m_bottom = 0.0f;
        frame.m_waist = lines.m_waist;
        frame.m_cowl = 0.6f * frame.m_nose;
        frame.m_aircraft.m_load = loadOf(m_recipe, load);
    }

    /// Takes the measures of the wing and the tail into `frame`.
    static void measure(const AircraftPlan& plan, VehicleFrame& frame) {
        const auto plateOf = [](const Wing& wing) {
            return PlateMeasures{
                .m_rootFront = wing.middleAt(0.0f, 0.0f),
                .m_rootRear = wing.middleAt(0.0f, 1.0f),
                .m_tipFront = wing.middleAt(1.0f, 0.0f),
                .m_tipRear = wing.middleAt(1.0f, 1.0f),
                .m_thick = length(wing.at(0.0f, 0.3f, true) - wing.at(0.0f, 0.3f, false))};
        };
        AircraftMeasures& aircraft = frame.m_aircraft;
        aircraft.m_tailPlate = plateOf(plan.m_tailplane);
        aircraft.m_finPlate = plateOf(plan.m_fin);
        if (plan.m_wing.has_value()) {
            const Wing& wing = *plan.m_wing;
            aircraft.m_wingPlate = plateOf(wing);
            aircraft.m_halfSpan = wing.middleAt(1.0f, 0.5f).x;
            aircraft.m_wing = wing.middleAt(0.42f, 0.30f);
            const Vec3 root = wing.middleAt(0.0f, 0.5f);
            aircraft.m_wingArea = 2.0f * (wing.area() + root.x * wing.chordAt(0.0f));
        }
        aircraft.m_finTop = plan.m_fin.middleAt(1.0f, 0.5f);
        aircraft.m_tailReach = plan.m_tailplane.middleAt(1.0f, 0.5f).x;
        frame.m_tail =
            std::min({frame.m_tail, plan.m_fin.middleAt(1.0f, 1.0f).z, plan.m_tailplane.middleAt(1.0f, 1.0f).z});
    }

    /// A bay in the underside of `fuselage` between two stations.
    [[nodiscard]] BayPlan bay(const Fuselage& fuselage, float front, float rear, float halfWide) const {
        BayPlan bay{
            .m_rear = m_stations.along(rear), .m_front = m_stations.along(front), .m_halfWide = halfWide * m_wide};
        const float around = bay.m_halfWide / fuselage.girth() - 0.25f;
        bay.m_hinge = {fuselage.at(around, bay.m_rear), fuselage.at(around, bay.m_front)};
        return bay;
    }

    /// A pair of wheels or, `across` 0, a single one, as large as the recipe has it.
    [[nodiscard]] Axle axle(float along, float across, float radius, float width, bool steers) const {
        const float size = 1.0f + WHEEL_RANGE * m_recipe.m_wheelSize;
        return {
            .m_wheelRadius = radius * size,
            .m_rimRadius = 0.52f * radius * size,
            .m_tyreWidth = width * size * (1.0f + 0.15f * m_recipe.m_tyreWidth),
            .m_along = along,
            .m_across = across,
            .m_steers = steers,
            .m_isSingle = across <= 0.0f};
    }

    /// How much longer than usual the legs of an undercarriage are that is `height` high.
    [[nodiscard]] float legs(float height) const noexcept {
        return CLEARANCE_RANGE * m_recipe.m_clearance * height;
    }

private:
    template <typename Place>
    [[nodiscard]] Wing wingOf(std::initializer_list<Rib> ribs, float camber, const Place& place) const {
        std::vector<WingCut> cuts;
        for (const Rib& rib : ribs) {
            const Vec3 front = place(rib);
            cuts.push_back(
                {.m_front = at(front.x, front.y, front.z),
                 .m_chord = rib.m_chord,
                 .m_thick = rib.m_thick,
                 .m_twist = rib.m_twist});
        }
        return Wing(std::move(cuts), camber);
    }

    const VehicleRecipe& m_recipe;
    float m_wide = 1.0f;
    /// The height that a wider fuselage grows from.
    float m_axis = 0.0f;
    Stations m_stations{};
};

/// Puts the wheels of an undercarriage with a leg at the front below their legs, and the origin between them.
void standOn(AircraftPlan& plan, const Axle& front, const Axle& main) {
    VehicleFrame& frame = plan.m_frame;
    frame.m_axles = {front, main};
    frame.m_axleCount = 2;
    plan.m_frontLeg.m_axle = {0.0f, front.m_wheelRadius, front.m_along};
    plan.m_mainLeg.m_axle = {main.m_across, main.m_wheelRadius, main.m_along};
}

/// Where the brace of `leg` meets the body: on its hinge, so that it stays there while the leg folds, above it.
Vec3 braceOf(const GearLeg& leg, float reach) {
    return leg.m_hinge + leg.m_axis * std::copysign(reach, leg.m_axis.y);
}

/// How far the tyres of `axle` are from the middle between them where it has two at each side.
float apartOf(const Axle& axle) {
    return 0.62f * axle.m_tyreWidth;
}

/// The outline of a door in the left side of `fuselage` around `station`.
Outline doorOf(
    const Stations& stations,
    const Fuselage& fuselage,
    float station,
    float half,
    float low,
    float high,
    float round = 0.14f) {
    const float along = stations.along(station);
    return {
        fuselage.corner(along - half, low + stations.m_lift, round),
        fuselage.corner(along + half, low + stations.m_lift, round),
        fuselage.corner(along + half, high + stations.m_lift, round),
        fuselage.corner(along - half, high + stations.m_lift, round)};
}

/// An outline in the left side of `fuselage` with a slanting front edge.
struct Slanted {
    float m_rear = 0.0f;
    float m_frontLow = 0.0f;
    float m_frontHigh = 0.0f;
    float m_low = 0.0f;
    float m_high = 1.0f;
    float m_round = 0.10f;
};

Outline slantedOf(const Stations& stations, const Fuselage& fuselage, const Slanted& form) {
    const auto corner = [&](float station, float height) {
        return fuselage.corner(stations.along(station), height + stations.m_lift, form.m_round);
    };
    return {
        corner(form.m_rear, form.m_low),
        corner(form.m_frontLow, form.m_low),
        corner(form.m_frontHigh, form.m_high),
        corner(form.m_rear, form.m_high)};
}

/// Where the left side of `fuselage` is at `station` and `height`.
Vec3 sideOf(const Stations& stations, const Fuselage& fuselage, float station, float height) {
    const float along = stations.along(station);
    return fuselage.at(fuselage.aroundAt(along, height + stations.m_lift), along);
}

/// The glass between two stations. The piece between two others opens, and is hinged at its rear end.
CanopyPlan canopyOf(
    const Drawing& drawing,
    const Fuselage& fuselage,
    std::array<float, 2> stations,
    std::array<float, 2> opening,
    float halfWide,
    float rise,
    float highest) {
    const auto along = [&](float station) { return drawing.at(0.0f, 0.0f, station).z; };
    CanopyPlan canopy{
        .m_rear = along(stations[1]),
        .m_front = along(stations[0]),
        .m_halfWide = halfWide * drawing.wide(),
        .m_rise = rise * drawing.wide(),
        .m_highest = highest,
        .m_first = along(opening[1]),
        .m_last = along(opening[0])};
    canopy.m_hinge = {
        0.0f,
        fuselage.at(fuselage.aroundAside(canopy.m_first, 0.8f * canopy.m_halfWide), canopy.m_first).y,
        canopy.m_first};
    return canopy;
}

/// What is around an engine whose front end is at `front`, `halfWide` to each side and `size` long.
Aabb nacelleOf(const Vec3& front, float halfWide, float size) {
    const Vec3 aside{halfWide, halfWide, 0.0f};
    return {.min = front - aside - AHEAD * size, .max = front + aside};
}

/// How far the main rotor of a helicopter reaches at most without touching its tail.
float clearOfTail(const AircraftPlan& plan) {
    constexpr float ROOM = 0.06f;
    const AircraftMeasures& measures = plan.m_frame.m_aircraft;
    const float tail = std::max(plan.m_fin.middleAt(1.0f, 0.0f).z, measures.m_tailRotor.z + measures.m_tailRotorRadius);
    return measures.m_rotor.z - tail - ROOM;
}

AircraftPlan lightHelicopterOf(const VehicleRecipe& recipe) {
    Drawing drawing(recipe, 2.45f, 10.45f);
    drawing.stretchBetween(2.0f, 9.0f);
    drawing.stations().m_lift = drawing.legs(0.55f);
    constexpr std::array CUTS{
        Cut{0.00f, 0.42f, 1.36f, 1.04f, 0.78f, 2.0f, 2.2f},
        Cut{0.25f, 0.60f, 1.46f, 1.05f, 0.66f, 2.1f, 2.3f},
        Cut{0.60f, 0.76f, 1.66f, 1.10f, 0.58f, 2.2f, 2.6f},
        Cut{1.10f, 0.87f, 2.00f, 1.20f, 0.54f, 2.4f, 3.0f},
        Cut{1.70f, 0.92f, 2.29f, 1.30f, 0.53f, 2.8f, 3.2f},
        Cut{2.40f, 0.93f, 2.40f, 1.34f, 0.53f, 3.0f, 3.2f},
        Cut{3.40f, 0.91f, 2.40f, 1.36f, 0.55f, 3.0f, 3.0f},
        Cut{4.10f, 0.80f, 2.36f, 1.46f, 0.72f, 2.7f, 2.6f},
        Cut{4.80f, 0.55f, 2.27f, 1.66f, 1.12f, 2.3f, 2.2f},
        Cut{5.50f, 0.32f, 2.19f, 1.86f, 1.50f, 2.0f, 2.0f},
        Cut{6.60f, 0.23f, 2.16f, 1.93f, 1.70f, 2.0f, 2.0f},
        Cut{10.20f, 0.15f, 2.20f, 2.05f, 1.90f, 2.0f, 2.0f},
        Cut{10.45f, 0.13f, 2.19f, 2.06f, 1.93f, 2.0f, 2.0f}};
    Fuselage fuselage = drawing.fuselage(CUTS, 1.02f, 0.55f, 2.06f, 0.10f, 0.53f);
    AircraftPlan plan{
        .m_fuselage = std::move(fuselage),
        .m_tailplane =
            drawing.tail({{0.10f, 2.02f, 8.35f, 0.46f, 0.12f, -0.05f}, {1.20f, 2.02f, 8.39f, 0.42f, 0.12f, -0.05f}}),
        .m_fin = drawing.tail(
            {{0.0f, 2.12f, 9.42f, 0.86f, 0.14f},
             {0.0f, 2.75f, 9.86f, 0.66f, 0.13f},
             {0.0f, 3.12f, 10.12f, 0.50f, 0.12f}})};
    drawing.frame(plan.m_frame, plan.m_fuselage, 1.0f, 2250.0f);
    Drawing::measure(plan, plan.m_frame);
    AircraftMeasures& aircraft = plan.m_frame.m_aircraft;
    aircraft.m_rotor = drawing.at(0.0f, 3.24f, 2.62f);
    aircraft.m_rotorRadius = 5.35f * (1.0f + SPAN_RANGE * recipe.m_wingSpan);
    aircraft.m_tailRotor = plan.m_fin.middleAt(0.24f, 0.60f) + Vec3{-0.34f, 0.0f, 0.0f};
    aircraft.m_tailRotorRadius = 0.93f;
    if (recipe.m_tailRotor == TailRotor::SHROUDED) {
        aircraft.m_tailRotor = plan.m_fin.middleAt(0.16f, 0.70f);
        aircraft.m_tailRotorRadius = 0.50f;
    }
    aircraft.m_rotorRadius = std::min(aircraft.m_rotorRadius, clearOfTail(plan));
    aircraft.m_thrust = aircraft.m_rotor;
    aircraft.m_skid = {
        Vec3{1.08f, 0.0f, drawing.at(0.0f, 0.0f, 3.95f).z}, Vec3{1.08f, 0.0f, drawing.at(0.0f, 0.0f, 0.85f).z}};
    plan.m_engine = drawing.at(0.0f, 2.62f, 3.60f);
    plan.m_frame.m_engine = plan.m_engine;
    plan.m_floor = drawing.at(0.0f, 0.70f, 0.0f).y;
    plan.m_pilot = drawing.at(-0.40f, 1.10f, 1.62f);
    plan.m_passenger = drawing.at(0.40f, 1.10f, 1.62f);
    const Stations& stations = drawing.stations();
    const Fuselage& hull = plan.m_fuselage;
    plan.m_doors = {
        {.m_part = Part::DOOR_FRONT_LEFT,
         .m_outline = slantedOf(stations, hull, {2.30f, 1.26f, 1.74f, 0.76f, 2.08f}),
         .m_windows = {slantedOf(stations, hull, {2.20f, 1.42f, 1.78f, 1.22f, 2.01f})},
         .m_pivot = sideOf(stations, hull, 1.32f, 1.10f),
         .m_widest = 1.25f},
        {.m_part = Part::DOOR_REAR_LEFT,
         .m_outline = slantedOf(stations, hull, {3.40f, 2.36f, 2.36f, 0.76f, 2.08f}),
         .m_windows = {slantedOf(stations, hull, {3.28f, 2.48f, 2.48f, 1.22f, 2.01f})},
         .m_pivot = sideOf(stations, hull, 2.9f, 1.10f),
         .m_widest = 0.0f,
         .m_slide = {0.085f, 0.0f, -1.02f}}};
    plan.m_stations = drawing.stations();
    plan.m_wide = drawing.wide();
    return plan;
}

AircraftPlan transportHelicopterOf(const VehicleRecipe& recipe) {
    Drawing drawing(recipe, 8.35f, 15.2f);
    drawing.stretchBetween(4.6f, 13.0f);
    drawing.stations().m_lift = drawing.legs(0.5f);
    constexpr std::array CUTS{
        Cut{0.00f, 0.34f, 1.44f, 1.22f, 0.98f, 2.2f, 2.2f},
        Cut{0.35f, 0.55f, 1.62f, 1.26f, 0.80f, 2.3f, 2.4f},
        Cut{0.90f, 0.79f, 1.80f, 1.32f, 0.63f, 2.5f, 2.8f},
        Cut{1.45f, 0.95f, 2.02f, 1.40f, 0.56f, 2.8f, 3.2f},
        Cut{2.30f, 1.08f, 2.50f, 1.48f, 0.54f, 3.2f, 3.6f},
        Cut{3.00f, 1.14f, 2.68f, 1.52f, 0.54f, 3.6f, 4.0f},
        Cut{5.00f, 1.17f, 2.72f, 1.54f, 0.54f, 3.8f, 4.0f},
        Cut{7.60f, 1.17f, 2.72f, 1.56f, 0.58f, 3.6f, 3.6f},
        Cut{8.80f, 0.98f, 2.66f, 1.64f, 0.78f, 3.0f, 3.0f},
        Cut{10.20f, 0.62f, 2.55f, 1.78f, 1.08f, 2.6f, 2.6f},
        Cut{12.20f, 0.42f, 2.38f, 1.84f, 1.32f, 2.4f, 2.4f},
        Cut{13.60f, 0.30f, 2.30f, 1.86f, 1.42f, 2.4f, 2.4f},
        Cut{14.40f, 0.16f, 2.24f, 1.90f, 1.62f, 2.2f, 2.2f}};
    Fuselage fuselage = drawing.fuselage(CUTS, 1.18f, 0.45f, 1.94f, 0.25f, 0.54f);
    AircraftPlan plan{
        .m_fuselage = std::move(fuselage),
        .m_tailplane = drawing.tail(
            {{0.14f, 1.72f, 13.55f, 1.10f, 0.12f},
             {2.16f, 1.72f, 13.75f, 0.86f, 0.11f},
             {2.20f, 1.72f, 13.82f, 0.70f, 0.08f}}),
        .m_fin = drawing.tail(
            {{0.0f, 1.90f, 12.95f, 1.50f, 0.17f},
             {0.0f, 2.35f, 13.25f, 1.38f, 0.16f},
             {0.0f, 3.72f, 14.65f, 0.95f, 0.15f},
             {0.0f, 4.00f, 14.92f, 0.62f, 0.13f}})};
    drawing.frame(plan.m_frame, plan.m_fuselage, 1.1f, 7800.0f);
    Drawing::measure(plan, plan.m_frame);
    VehicleFrame& frame = plan.m_frame;
    const Axle front = drawing.axle(drawing.at(0.0f, 0.0f, 3.95f).z, 1.36f, 0.33f, 0.24f, false);
    frame.m_axles = {front, drawing.axle(drawing.at(0.0f, 0.0f, 12.75f).z, 0.0f, 0.20f, 0.15f, true)};
    frame.m_axleCount = 2;
    AircraftMeasures& aircraft = frame.m_aircraft;
    aircraft.m_rotor = drawing.at(0.0f, 3.76f, 5.65f);
    aircraft.m_rotorRadius = 8.18f * (1.0f + SPAN_RANGE * recipe.m_wingSpan);
    aircraft.m_tailRotor = plan.m_fin.middleAt(0.90f, 0.55f) + Vec3{-0.34f, 0.0f, 0.0f};
    aircraft.m_tailRotorRadius = 1.67f;
    if (recipe.m_tailRotor == TailRotor::SHROUDED) {
        aircraft.m_tailRotor = plan.m_fin.middleAt(0.42f, 0.50f);
        aircraft.m_tailRotorRadius = 0.72f;
    }
    aircraft.m_rotorRadius = std::min(aircraft.m_rotorRadius, clearOfTail(plan));
    aircraft.m_thrust = aircraft.m_rotor;
    plan.m_engine = drawing.at(0.62f, 2.98f, 5.05f);
    frame.m_engine = drawing.at(0.0f, 2.95f, 6.4f);
    plan.m_floor = drawing.at(0.0f, 0.86f, 0.0f).y;
    plan.m_pilot = drawing.at(-0.52f, 1.30f, 2.75f);
    plan.m_passenger = drawing.at(0.52f, 1.30f, 2.75f);
    plan.m_mainLeg.m_hinge = drawing.at(1.10f, 0.98f, 2.95f);
    const Stations& stations = drawing.stations();
    const Fuselage& hull = plan.m_fuselage;
    plan.m_doors = {
        {.m_part = Part::DOOR_FRONT_LEFT,
         .m_outline = slantedOf(stations, hull, {3.02f, 1.86f, 2.48f, 0.74f, 2.42f}),
         .m_windows = {slantedOf(stations, hull, {2.90f, 2.10f, 2.50f, 1.48f, 2.33f})},
         .m_pivot = sideOf(stations, hull, 1.92f, 1.30f),
         .m_widest = 1.25f},
        {.m_part = Part::DOOR_REAR_LEFT,
         .m_outline = slantedOf(stations, hull, {6.10f, 4.36f, 4.36f, 0.74f, 2.42f}),
         .m_windows =
             {slantedOf(stations, hull, {5.92f, 5.30f, 5.30f, 1.46f, 2.26f, 0.12f}),
              slantedOf(stations, hull, {5.16f, 4.54f, 4.54f, 1.46f, 2.26f, 0.12f})},
         .m_pivot = sideOf(stations, hull, 5.2f, 1.30f),
         .m_widest = 0.0f,
         .m_slide = {0.10f, 0.0f, -1.76f}}};
    plan.m_stations = drawing.stations();
    plan.m_wide = drawing.wide();
    return plan;
}

AircraftPlan airlinerOf(const VehicleRecipe& recipe) {
    Drawing drawing(recipe, 11.39f, 37.4f);
    drawing.stretchBetween(6.8f, 24.0f, 1.2f);
    drawing.stations().m_lift = drawing.legs(1.7f);
    constexpr std::array CUTS{
        Cut{0.00f, 0.62f, 3.86f, 3.24f, 2.66f},
        Cut{0.45f, 0.93f, 4.10f, 3.26f, 2.42f},
        Cut{1.10f, 1.25f, 4.42f, 3.32f, 2.16f},
        Cut{1.80f, 1.50f, 4.78f, 3.42f, 1.98f},
        Cut{2.70f, 1.72f, 5.34f, 3.56f, 1.84f},
        Cut{3.70f, 1.86f, 5.66f, 3.68f, 1.76f},
        Cut{5.20f, 1.955f, 5.82f, 3.76f, 1.72f},
        Cut{7.00f, 1.975f, 5.86f, 3.79f, 1.72f},
        Cut{24.00f, 1.975f, 5.86f, 3.79f, 1.72f},
        Cut{27.50f, 1.80f, 5.86f, 3.98f, 2.16f},
        Cut{31.00f, 1.34f, 5.80f, 4.40f, 3.04f},
        Cut{34.50f, 0.72f, 5.60f, 4.78f, 4.02f},
        Cut{36.90f, 0.30f, 5.36f, 5.02f, 4.70f},
        Cut{37.40f, 0.22f, 5.28f, 5.04f, 4.80f}};
    Fuselage fuselage = drawing.fuselage(CUTS, 3.10f, 0.62f, 5.04f, 0.0f, 1.72f);
    const bool hasWinglets = recipe.m_wingTips == WingTips::WINGLETS;
    Wing wing = hasWinglets ? drawing.wing(
                                  {{1.40f, 2.24f, 11.40f, 6.55f, 0.150f, 0.05f},
                                   {1.98f, 2.30f, 11.70f, 6.15f, 0.148f, 0.05f},
                                   {6.40f, 2.72f, 14.02f, 3.80f, 0.125f, 0.03f},
                                   {15.90f, 3.68f, 18.98f, 1.74f, 0.110f, -0.01f},
                                   {16.75f, 3.84f, 19.52f, 1.46f, 0.100f, -0.01f},
                                   {17.18f, 4.12f, 19.98f, 1.24f, 0.095f, 0.0f},
                                   {17.36f, 4.62f, 20.46f, 1.02f, 0.090f, 0.0f},
                                   {17.62f, 5.92f, 21.40f, 0.58f, 0.085f, 0.0f},
                                   {17.64f, 6.02f, 21.58f, 0.36f, 0.060f, 0.0f}},
                                  0.018f)
                            : drawing.wing(
                                  {{1.40f, 2.24f, 11.40f, 6.55f, 0.150f, 0.05f},
                                   {1.98f, 2.30f, 11.70f, 6.15f, 0.148f, 0.05f},
                                   {6.40f, 2.72f, 14.02f, 3.80f, 0.125f, 0.03f},
                                   {15.90f, 3.68f, 18.98f, 1.74f, 0.110f, -0.01f},
                                   {16.90f, 3.80f, 19.52f, 1.50f, 0.105f, -0.01f},
                                   {17.10f, 3.82f, 19.70f, 1.20f, 0.080f, -0.01f}},
                                  0.018f);
    AircraftPlan plan{
        .m_fuselage = std::move(fuselage),
        .m_wing = std::move(wing),
        .m_tailplane = drawing.tail(
            {{0.55f, 4.92f, 31.60f, 4.10f, 0.11f},
             {6.05f, 5.50f, 35.15f, 1.50f, 0.10f},
             {6.25f, 5.52f, 35.40f, 1.15f, 0.07f}}),
        .m_fin = drawing.tail(
            {{0.0f, 5.40f, 28.95f, 6.40f, 0.10f},
             {0.0f, 6.00f, 29.95f, 5.62f, 0.10f},
             {0.0f, 11.45f, 34.75f, 1.98f, 0.10f},
             {0.0f, 11.72f, 35.10f, 1.50f, 0.07f}})};
    drawing.frame(plan.m_frame, plan.m_fuselage, 1.5f, 66000.0f);
    Drawing::measure(plan, plan.m_frame);
    plan.m_frontBay = drawing.bay(plan.m_fuselage, 3.45f, 5.42f, 0.30f);
    plan.m_frontLeg = {
        .m_hinge = drawing.at(0.0f, 2.00f, 5.10f),
        .m_radius = 0.085f,
        .m_axis = {-1.0f, 0.0f, 0.0f},
        .m_fold = 1.70f,
        .m_brace = drawing.at(0.0f, 1.95f, 4.10f)};
    plan.m_mainLeg = {
        .m_hinge = drawing.at(3.36f, 2.27f, 17.10f), .m_radius = 0.125f, .m_brace = drawing.at(3.34f, 2.30f, 16.00f)};
    standOn(
        plan,
        drawing.axle(drawing.at(0.0f, 0.0f, 5.07f).z, 0.0f, 0.38f, 0.22f, true),
        drawing.axle(drawing.at(0.0f, 0.0f, 17.71f).z, 3.795f, 0.585f, 0.42f, false));
    plan.m_frontLeg.m_apart = apartOf(plan.m_frame.m_axles[0]);
    plan.m_mainLeg.m_apart = apartOf(plan.m_frame.m_axles[1]);
    plan.m_mainLeg.foldTo({-1.0f, -0.09f, 0.0f}, {0.0f, -1.0f, 0.0f});
    plan.m_engine = drawing.at(5.75f, 1.84f, 10.35f);
    plan.m_frame.m_engine = plan.m_engine;
    plan.m_frame.m_aircraft.m_thrust = plan.m_engine;
    plan.m_frame.m_aircraft.m_nacelle = nacelleOf(plan.m_engine, 1.1f, 4.2f);
    plan.m_floor = drawing.at(0.0f, 3.10f, 0.0f).y;
    plan.m_pilot = drawing.at(0.52f, 3.60f, 3.10f);
    plan.m_passenger = drawing.at(-0.52f, 3.60f, 3.10f);
    const auto aside = [&](float place) { return plan.m_wing->shareAside(place); };
    plan.m_wingFlaps = {
        {Part::FLAP_LEFT, aside(2.35f), aside(6.25f), 0.735f},
        {Part::FLAP_LEFT, aside(6.45f), aside(12.6f), 0.735f},
        {Part::AILERON_LEFT, aside(12.9f), aside(16.0f), 0.750f}};
    plan.m_elevator = {Part::ELEVATOR_LEFT, 0.14f, 0.95f, 0.70f};
    plan.m_rudder = {Part::RUDDER, 0.14f, 0.96f, 0.70f};
    const Stations& stations = drawing.stations();
    plan.m_doors = {
        {.m_part = Part::DOOR_FRONT_LEFT,
         .m_outline = doorOf(stations, plan.m_fuselage, 5.05f, 0.42f, 3.16f, 5.02f),
         .m_pivot = sideOf(stations, plan.m_fuselage, 4.61f, 4.0f) + Vec3{0.05f, 0.0f, 0.0f},
         .m_widest = 2.6f,
         .m_isPair = false}};
    plan.m_stations = drawing.stations();
    plan.m_wide = drawing.wide();
    return plan;
}

AircraftPlan regionalAirlinerOf(const VehicleRecipe& recipe) {
    Drawing drawing(recipe, 8.10f, 29.4f);
    drawing.stretchBetween(4.6f, 19.0f, 1.2f);
    drawing.stations().m_lift = drawing.legs(1.05f);
    constexpr std::array CUTS{
        Cut{0.00f, 0.26f, 2.06f, 1.80f, 1.56f},
        Cut{0.50f, 0.56f, 2.36f, 1.84f, 1.32f},
        Cut{1.20f, 0.86f, 2.64f, 1.94f, 1.18f},
        Cut{1.80f, 1.03f, 2.94f, 2.06f, 1.12f},
        Cut{2.60f, 1.18f, 3.46f, 2.24f, 1.08f},
        Cut{3.60f, 1.29f, 3.70f, 2.36f, 1.05f},
        Cut{4.80f, 1.345f, 3.76f, 2.41f, 1.05f},
        Cut{19.20f, 1.345f, 3.76f, 2.41f, 1.05f},
        Cut{22.00f, 1.20f, 3.76f, 2.54f, 1.38f},
        Cut{25.00f, 0.82f, 3.68f, 2.82f, 2.02f},
        Cut{28.00f, 0.38f, 3.52f, 3.10f, 2.72f},
        Cut{29.40f, 0.16f, 3.42f, 3.22f, 3.04f}};
    Fuselage fuselage = drawing.fuselage(CUTS, 1.78f, 0.42f, 3.22f, 0.16f, 1.05f);
    AircraftPlan plan{
        .m_fuselage = std::move(fuselage),
        .m_wing = drawing.wing(
            {{0.0f, 4.02f, 11.55f, 3.10f, 0.170f, 0.04f},
             {4.40f, 4.06f, 11.62f, 2.95f, 0.170f, 0.04f},
             {13.35f, 4.40f, 12.16f, 1.52f, 0.130f, 0.0f},
             {13.90f, 4.42f, 12.30f, 1.26f, 0.110f, 0.0f},
             {14.05f, 4.425f, 12.50f, 0.86f, 0.080f, 0.0f}},
            0.022f),
        .m_tailplane = drawing.tail(
            {{0.0f, 7.98f, 26.55f, 2.20f, 0.11f},
             {4.45f, 7.98f, 27.05f, 1.22f, 0.10f},
             {4.65f, 7.98f, 27.25f, 0.88f, 0.07f}},
            {.m_height = 3.50f, .m_station = 22.20f}),
        .m_fin = drawing.tail(
            {{0.0f, 3.50f, 22.20f, 5.80f, 0.12f},
             {0.0f, 4.15f, 23.35f, 4.85f, 0.13f},
             {0.0f, 7.60f, 26.20f, 2.62f, 0.13f},
             {0.0f, 8.02f, 26.55f, 2.35f, 0.12f}})};
    drawing.frame(plan.m_frame, plan.m_fuselage, 1.3f, 24000.0f);
    Drawing::measure(plan, plan.m_frame);
    plan.m_frontBay = drawing.bay(plan.m_fuselage, 0.95f, 2.58f, 0.24f);
    plan.m_frontLeg = {
        .m_hinge = drawing.at(0.0f, 1.36f, 2.38f),
        .m_radius = 0.06f,
        .m_axis = {-1.0f, 0.0f, 0.0f},
        .m_fold = 1.75f,
        .m_brace = drawing.at(0.0f, 1.31f, 1.62f)};
    plan.m_mainLeg = {
        .m_hinge = drawing.at(4.40f, 3.12f, 13.55f),
        .m_radius = 0.085f,
        .m_axis = {1.0f, 0.0f, 0.0f},
        .m_fold = 1.55f,
        .m_brace = drawing.at(4.40f, 3.06f, 14.20f)};
    standOn(
        plan,
        drawing.axle(drawing.at(0.0f, 0.0f, 2.30f).z, 0.0f, 0.29f, 0.17f, true),
        drawing.axle(drawing.at(0.0f, 0.0f, 13.90f).z, 4.40f, 0.52f, 0.30f, false));
    plan.m_frontLeg.m_apart = apartOf(plan.m_frame.m_axles[0]);
    plan.m_mainLeg.m_apart = apartOf(plan.m_frame.m_axles[1]);
    plan.m_engine = drawing.at(4.40f, 3.52f, 9.10f);
    plan.m_frame.m_engine = plan.m_engine;
    plan.m_frame.m_aircraft.m_thrust = plan.m_engine;
    plan.m_frame.m_aircraft.m_nacelle = nacelleOf(plan.m_engine, 0.45f, 7.5f);
    plan.m_frame.m_aircraft.m_propellerRadius = 2.02f;
    plan.m_floor = drawing.at(0.0f, 1.75f, 0.0f).y;
    plan.m_pilot = drawing.at(0.45f, 2.20f, 2.55f);
    plan.m_passenger = drawing.at(-0.45f, 2.20f, 2.55f);
    const auto aside = [&](float place) { return plan.m_wing->shareAside(place); };
    plan.m_wingFlaps = {
        {Part::FLAP_LEFT, aside(1.55f), aside(3.75f), 0.74f},
        {Part::FLAP_LEFT, aside(5.05f), aside(9.3f), 0.74f},
        {Part::AILERON_LEFT, aside(9.5f), aside(13.3f), 0.74f}};
    plan.m_elevator = {Part::ELEVATOR_LEFT, 0.06f, 0.94f, 0.66f};
    plan.m_rudder = {Part::RUDDER, 0.10f, 0.93f, 0.66f};
    const Stations& stations = drawing.stations();
    plan.m_doors = {
        {.m_part = Part::DOOR_FRONT_LEFT,
         .m_outline = doorOf(stations, plan.m_fuselage, 4.35f, 0.38f, 1.62f, 3.22f),
         .m_pivot = sideOf(stations, plan.m_fuselage, 4.35f, 1.62f),
         .m_axis = {0.0f, 0.0f, -1.0f},
         .m_widest = 1.85f,
         .m_isPair = false}};
    plan.m_stations = drawing.stations();
    plan.m_wide = drawing.wide();
    return plan;
}

/// The air duct under the fuselage of a fighter with one engine.
Fuselage ductOf(const Drawing& drawing) {
    const auto along = [&](float station) { return drawing.at(0.0f, 0.0f, station).z; };
    const float lift = drawing.at(0.0f, 0.0f, 0.0f).y;
    const float wide = drawing.wide();
    return Fuselage(
        {.m_halfWidth =
             {{along(11.6f), 0.42f * wide},
              {along(9.8f), 0.64f * wide},
              {along(8.4f), 0.73f * wide},
              {along(6.6f), 0.68f * wide},
              {along(5.0f), 0.63f * wide},
              {along(4.15f), 0.60f * wide}},
         .m_top =
             {{along(11.6f), 1.64f + lift},
              {along(8.4f), 1.95f + lift},
              {along(6.4f), 1.86f + lift},
              {along(5.2f), 1.60f + lift},
              {along(4.15f), 1.37f + lift}},
         .m_waist =
             {{along(11.6f), 1.52f + lift},
              {along(8.4f), 1.50f + lift},
              {along(6.2f), 1.42f + lift},
              {along(4.15f), 1.15f + lift}},
         .m_foot =
             {{along(11.6f), 1.40f + lift},
              {along(9.8f), 1.12f + lift},
              {along(8.4f), 0.98f + lift},
              {along(6.6f), 0.90f + lift},
              {along(5.0f), 0.86f + lift},
              {along(4.15f), 0.87f + lift}},
         .m_upper = {{along(6.6f), 3.6f}, {along(4.15f), 2.3f}},
         .m_lower = {{0.0f, 2.4f}},
         .m_tail = {along(11.6f), 1.52f + lift, 0.0f},
         .m_nose = {along(4.15f), 1.17f + lift, 0.0f}});
}

AircraftPlan fighterOf(const VehicleRecipe& recipe) {
    Drawing drawing(recipe, 6.90f, 14.35f);
    drawing.stretchBetween(6.0f, 13.0f);
    drawing.stations().m_lift = drawing.legs(0.95f);
    constexpr std::array CUTS{
        Cut{0.00f, 0.030f, 1.98f, 1.95f, 1.92f},
        Cut{0.50f, 0.150f, 2.09f, 1.94f, 1.79f},
        Cut{1.20f, 0.285f, 2.22f, 1.94f, 1.66f},
        Cut{2.00f, 0.405f, 2.34f, 1.94f, 1.55f},
        Cut{3.00f, 0.510f, 2.47f, 1.94f, 1.46f, 2.2f, 2.2f},
        Cut{4.00f, 0.580f, 2.56f, 1.95f, 1.42f, 2.3f, 2.4f},
        Cut{5.20f, 0.660f, 2.66f, 1.96f, 1.40f, 2.3f, 2.6f},
        Cut{6.60f, 0.760f, 2.76f, 1.97f, 1.34f, 2.1f, 2.8f},
        Cut{8.40f, 0.830f, 2.72f, 1.98f, 1.26f, 2.0f, 2.8f},
        Cut{10.40f, 0.800f, 2.66f, 1.98f, 1.27f, 2.0f, 2.6f},
        Cut{12.20f, 0.690f, 2.58f, 1.99f, 1.36f, 2.0f, 2.2f},
        Cut{13.40f, 0.600f, 2.55f, 2.00f, 1.43f, 2.0f, 2.0f},
        Cut{13.55f, 0.590f, 2.55f, 2.00f, 1.44f, 2.0f, 2.0f}};
    Fuselage fuselage = drawing.fuselage(CUTS, 1.95f, 0.04f, 2.0f, 0.0f, 1.98f);
    AircraftPlan plan{
        .m_fuselage = std::move(fuselage),
        .m_wing = drawing.wing(
            {{0.50f, 1.98f, 7.20f, 4.60f, 0.050f},
             {1.02f, 1.98f, 7.64f, 4.12f, 0.045f},
             {4.62f, 1.98f, 10.68f, 1.10f, 0.040f},
             {4.70f, 1.98f, 10.80f, 0.94f, 0.030f}},
            0.006f),
        .m_tailplane = drawing.tail(
            {{0.78f, 1.93f, 11.85f, 2.35f, 0.045f},
             {2.62f, 1.66f, 13.45f, 1.00f, 0.040f},
             {2.80f, 1.635f, 13.72f, 0.55f, 0.030f}}),
        .m_fin = drawing.tail(
            {{0.0f, 2.48f, 9.80f, 3.60f, 0.055f},
             {0.0f, 2.98f, 10.42f, 3.02f, 0.050f},
             {0.0f, 4.98f, 12.62f, 1.30f, 0.045f},
             {0.0f, 5.07f, 12.76f, 1.08f, 0.030f}})};
    drawing.frame(plan.m_frame, plan.m_fuselage, 0.9f, 11500.0f);
    Drawing::measure(plan, plan.m_frame);
    plan.m_duct = ductOf(drawing);
    plan.m_frontBay = drawing.bay(*plan.m_duct, 4.72f, 6.10f, 0.20f);
    plan.m_frontLeg = {
        .m_hinge = drawing.at(0.0f, 0.97f, 4.88f),
        .m_radius = 0.045f,
        .m_axis = {1.0f, 0.0f, 0.0f},
        .m_fold = 1.95f,
        .m_brace = drawing.at(0.0f, 0.95f, 5.36f)};
    plan.m_mainLeg = {.m_hinge = drawing.at(0.62f, 1.32f, 8.55f), .m_radius = 0.055f};
    standOn(
        plan,
        drawing.axle(drawing.at(0.0f, 0.0f, 4.90f).z, 0.0f, 0.235f, 0.15f, true),
        drawing.axle(drawing.at(0.0f, 0.0f, 8.90f).z, 1.18f, 0.335f, 0.21f, false));
    plan.m_mainLeg.foldTo({-0.25f, 0.0f, 0.97f}, {0.0f, 1.0f, 0.0f});
    plan.m_mainLeg.m_brace = braceOf(plan.m_mainLeg, 0.30f);
    plan.m_engine = drawing.at(0.0f, 2.0f, 14.35f);
    plan.m_frame.m_engine = drawing.at(0.0f, 2.0f, 11.6f);
    plan.m_frame.m_aircraft.m_thrust = plan.m_engine;
    plan.m_frame.m_tail = std::min(plan.m_frame.m_tail, plan.m_engine.z);
    plan.m_floor = drawing.at(0.0f, 1.62f, 0.0f).y;
    plan.m_pilot = drawing.at(0.0f, 2.05f, 4.50f);
    plan.m_passenger = drawing.at(0.0f, 2.18f, 5.75f);
    const auto aside = [&](float place) { return plan.m_wing->shareAside(place); };
    plan.m_wingFlaps = {{Part::AILERON_LEFT, aside(1.05f), aside(3.55f), 0.79f}};
    plan.m_turnsTailplane = true;
    plan.m_elevator = {Part::ELEVATOR_LEFT, 0.0f, 1.0f, 0.52f};
    plan.m_rudder = {Part::RUDDER, 0.22f, 0.84f, 0.76f};
    const bool isForTwo = recipe.m_crew == Crew::TWO;
    plan.m_canopy = isForTwo ? canopyOf(drawing, plan.m_fuselage, {3.10f, 7.30f}, {3.10f, 6.75f}, 0.44f, 0.86f, 0.52f)
                             : canopyOf(drawing, plan.m_fuselage, {3.10f, 6.15f}, {3.10f, 5.25f}, 0.44f, 0.80f, 0.56f);
    plan.m_stations = drawing.stations();
    plan.m_wide = drawing.wide();
    return plan;
}

AircraftPlan twinFighterOf(const VehicleRecipe& recipe) {
    Drawing drawing(recipe, 7.95f, 17.1f);
    drawing.stretchBetween(7.0f, 15.0f);
    drawing.stations().m_lift = drawing.legs(1.0f);
    constexpr std::array CUTS{
        Cut{0.00f, 0.040f, 1.86f, 1.82f, 1.78f},
        Cut{0.50f, 0.180f, 2.01f, 1.83f, 1.63f},
        Cut{1.20f, 0.325f, 2.16f, 1.85f, 1.50f},
        Cut{2.20f, 0.470f, 2.31f, 1.88f, 1.36f, 2.1f, 2.1f},
        Cut{3.40f, 0.570f, 2.46f, 1.92f, 1.27f, 2.2f, 2.3f},
        Cut{4.80f, 0.640f, 2.60f, 1.96f, 1.22f, 2.2f, 2.6f},
        Cut{6.40f, 0.720f, 2.78f, 2.00f, 1.20f, 2.1f, 3.0f},
        Cut{8.00f, 0.860f, 2.80f, 2.02f, 1.18f, 2.2f, 3.2f},
        Cut{10.00f, 1.050f, 2.70f, 2.02f, 1.16f, 2.8f, 3.4f},
        Cut{12.40f, 1.150f, 2.60f, 2.00f, 1.22f, 3.4f, 3.4f},
        Cut{14.60f, 1.100f, 2.50f, 1.98f, 1.40f, 3.4f, 3.2f},
        Cut{16.10f, 0.960f, 2.42f, 1.98f, 1.54f, 3.2f, 3.0f}};
    Fuselage fuselage = drawing.fuselage(CUTS, 1.82f, 0.05f, 1.98f, 0.0f, 2.0f);
    AircraftPlan plan{
        .m_fuselage = std::move(fuselage),
        .m_wing = drawing.wing(
            {{0.70f, 2.22f, 8.55f, 5.00f, 0.050f},
             {1.55f, 2.21f, 9.05f, 4.40f, 0.048f},
             {6.05f, 2.08f, 11.45f, 1.82f, 0.040f},
             {6.18f, 2.076f, 11.60f, 1.52f, 0.030f}},
            0.006f),
        .m_tailplane = drawing.tail(
            {{1.05f, 1.96f, 13.75f, 2.70f, 0.045f},
             {3.32f, 1.86f, 15.90f, 1.15f, 0.040f},
             {3.50f, 1.85f, 16.18f, 0.70f, 0.030f}}),
        .m_fin = drawing.tail(
            {{0.98f, 2.35f, 11.35f, 3.05f, 0.055f},
             {1.10f, 2.70f, 11.72f, 2.62f, 0.050f},
             {1.82f, 4.70f, 13.55f, 1.25f, 0.045f},
             {1.85f, 4.79f, 13.70f, 1.00f, 0.030f}})};
    drawing.frame(plan.m_frame, plan.m_fuselage, 0.9f, 19500.0f);
    Drawing::measure(plan, plan.m_frame);
    plan.m_frontBay = drawing.bay(plan.m_fuselage, 3.72f, 5.34f, 0.22f);
    plan.m_frontLeg = {
        .m_hinge = drawing.at(0.0f, 1.45f, 5.20f),
        .m_radius = 0.065f,
        .m_axis = {-1.0f, 0.0f, 0.0f},
        .m_fold = 1.80f,
        .m_brace = drawing.at(0.0f, 1.42f, 4.94f)};
    plan.m_mainLeg = {.m_hinge = drawing.at(0.88f, 1.34f, 9.95f), .m_radius = 0.075f};
    standOn(
        plan,
        drawing.axle(drawing.at(0.0f, 0.0f, 5.25f).z, 0.0f, 0.28f, 0.15f, true),
        drawing.axle(drawing.at(0.0f, 0.0f, 10.65f).z, 1.55f, 0.38f, 0.28f, false));
    plan.m_frontLeg.m_apart = apartOf(plan.m_frame.m_axles[0]);
    plan.m_mainLeg.foldTo({-0.26f, 0.11f, -1.0f}, {0.0f, 1.0f, 0.0f});
    plan.m_mainLeg.m_brace = braceOf(plan.m_mainLeg, 0.42f);
    plan.m_engine = drawing.at(0.50f, 1.98f, 17.10f);
    plan.m_frame.m_engine = drawing.at(0.0f, 1.98f, 14.0f);
    plan.m_frame.m_aircraft.m_thrust = plan.m_engine;
    plan.m_frame.m_tail = std::min(plan.m_frame.m_tail, plan.m_engine.z);
    plan.m_floor = drawing.at(0.0f, 1.52f, 0.0f).y;
    plan.m_pilot = drawing.at(0.0f, 2.02f, 3.95f);
    plan.m_passenger = drawing.at(0.0f, 2.18f, 5.35f);
    const auto aside = [&](float place) { return plan.m_wing->shareAside(place); };
    plan.m_wingFlaps = {
        {Part::FLAP_LEFT, aside(1.60f), aside(3.85f), 0.77f}, {Part::AILERON_LEFT, aside(3.95f), aside(5.95f), 0.77f}};
    plan.m_hasTwoFins = true;
    plan.m_turnsTailplane = true;
    plan.m_elevator = {Part::ELEVATOR_LEFT, 0.0f, 1.0f, 0.52f};
    plan.m_rudder = {Part::RUDDER, 0.26f, 0.80f, 0.74f};
    const bool isForTwo = recipe.m_crew == Crew::TWO;
    plan.m_canopy = isForTwo ? canopyOf(drawing, plan.m_fuselage, {2.35f, 7.00f}, {3.15f, 6.60f}, 0.47f, 0.88f, 0.52f)
                             : canopyOf(drawing, plan.m_fuselage, {2.35f, 5.75f}, {3.15f, 5.30f}, 0.47f, 0.80f, 0.58f);
    plan.m_stations = drawing.stations();
    plan.m_wide = drawing.wide();
    return plan;
}

/// Adds the mirror images of `patches`.
void mirror(std::vector<HullPatch>& patches) {
    const std::vector<HullPatch> left = patches;
    for (HullPatch patch : left) {
        patch.m_middle = mirrored(patch.m_middle);
        patch.m_normal = mirrored(patch.m_normal);
        patches.push_back(patch);
    }
}

/// Puts what `plan` floats on into still water, and returns how high that stands above its keel.
float launch(AircraftPlan& plan, BoatHull& hull, float load) {
    BoatMeasures& boat = plan.m_frame.m_boat;
    boat.m_load = load;
    hull.addPatches(boat.m_patches, PATCHES_ALONG, PATCHES_AROUND);
    if (hull.aside() > 0.0f) {
        mirror(boat.m_patches);
    }
    const float level = waterlineOf(boat.m_patches, load);
    hull.lift(-level);
    float lowest = 0.0f;
    for (HullPatch& patch : boat.m_patches) {
        patch.m_middle.y -= level;
        lowest = std::min(lowest, patch.m_middle.y);
    }
    boat.m_buoyancy = buoyancyOf(boat.m_patches, 0.0f);
    plan.m_frame.m_bottom = lowest;
    return level;
}

/// The hull of a seaplane from `rear` to `front`, whose curves are given at `knots` from 0 at the stern to 1.
struct HullKnot {
    float m_share = 0.0f;
    float m_sheerWidth = 0.0f;
    float m_sheerHeight = 0.0f;
    float m_chineWidth = 0.0f;
    float m_chineHeight = 0.0f;
    float m_keelHeight = 0.0f;
};

BoatHull hullOf(std::span<const HullKnot> knots, float rear, float front, float aside) {
    const auto curveOf = [&](float HullKnot::*value) {
        std::vector<Curve::Knot> values;
        for (const HullKnot& knot : knots) {
            values.push_back({knot.m_share, knot.*value});
        }
        return Curve(values);
    };
    return BoatHull(
        {.m_sheerWidth = curveOf(&HullKnot::m_sheerWidth),
         .m_sheerHeight = curveOf(&HullKnot::m_sheerHeight),
         .m_chineWidth = curveOf(&HullKnot::m_chineWidth),
         .m_chineHeight = curveOf(&HullKnot::m_chineHeight),
         .m_keelHeight = curveOf(&HullKnot::m_keelHeight),
         .m_stern = {rear, rear, rear},
         .m_stem = {front, front, front},
         .m_bilge = Bilge::HARD,
         .m_aside = aside});
}

AircraftPlan floatplaneOf(const VehicleRecipe& recipe) {
    Drawing drawing(recipe, 3.35f, 8.9f);
    drawing.stretchBetween(2.6f, 8.0f);
    constexpr std::array FLOAT{
        HullKnot{0.00f, 0.20f, 0.66f, 0.17f, 0.50f, 0.40f},
        HullKnot{0.20f, 0.40f, 0.76f, 0.37f, 0.38f, 0.22f},
        HullKnot{0.455f, 0.49f, 0.82f, 0.47f, 0.27f, 0.10f},
        HullKnot{0.465f, 0.49f, 0.82f, 0.47f, 0.22f, 0.00f},
        HullKnot{0.65f, 0.49f, 0.85f, 0.47f, 0.23f, 0.01f},
        HullKnot{0.82f, 0.42f, 0.90f, 0.40f, 0.34f, 0.10f},
        HullKnot{0.94f, 0.26f, 0.94f, 0.24f, 0.56f, 0.32f},
        HullKnot{1.00f, 0.08f, 0.95f, 0.07f, 0.78f, 0.62f}};
    const float load = loadOf(recipe, 2540.0f);
    const float apart = 1.42f * (1.0f + 0.10f * recipe.m_track);
    BoatHull hull = hullOf(FLOAT, drawing.stations().along(6.95f), drawing.stations().along(-0.35f), apart);
    AircraftPlan water{
        .m_fuselage = Fuselage({.m_tail = {-1.0f}, .m_nose = {1.0f}}),
        .m_tailplane = Wing({{}, {.m_front = {1.0f, 0.0f, 0.0f}}}),
        .m_fin = Wing({{}, {.m_front = {0.0f, 1.0f, 0.0f}}})};
    drawing.stations().m_lift = drawing.legs(0.75f) - launch(water, hull, load);
    constexpr std::array CUTS{
        Cut{0.92f, 0.57f, 2.90f, 2.33f, 1.74f, 2.1f, 2.1f},
        Cut{1.40f, 0.61f, 2.86f, 2.30f, 1.64f, 2.8f, 2.8f},
        Cut{1.90f, 0.64f, 2.90f, 2.26f, 1.57f, 3.4f, 3.8f},
        Cut{2.45f, 0.66f, 3.22f, 2.26f, 1.55f, 4.4f, 4.4f},
        Cut{3.20f, 0.67f, 3.25f, 2.26f, 1.55f, 5.0f, 4.6f},
        Cut{4.30f, 0.65f, 3.23f, 2.28f, 1.59f, 4.8f, 4.4f},
        Cut{5.10f, 0.54f, 3.06f, 2.32f, 1.70f, 3.6f, 3.6f},
        Cut{6.40f, 0.36f, 2.86f, 2.38f, 1.90f, 2.8f, 2.8f},
        Cut{7.80f, 0.19f, 2.68f, 2.42f, 2.12f, 2.4f, 2.4f},
        Cut{8.90f, 0.07f, 2.56f, 2.44f, 2.30f, 2.2f, 2.2f}};
    Fuselage fuselage = drawing.fuselage(CUTS, 2.33f, 0.0f, 2.43f, 0.12f, 1.55f);
    AircraftPlan plan{
        .m_fuselage = std::move(fuselage),
        .m_wing = drawing.wing(
            {{0.0f, 3.27f, 2.22f, 1.62f, 0.135f, 0.02f},
             {6.45f, 3.47f, 2.22f, 1.62f, 0.130f, 0.02f},
             {6.95f, 3.485f, 2.30f, 1.42f, 0.125f, 0.02f},
             {7.22f, 3.49f, 2.48f, 1.00f, 0.110f, 0.02f},
             {7.32f, 3.492f, 2.72f, 0.42f, 0.080f, 0.02f}},
            0.028f),
        .m_tailplane = drawing.tail(
            {{0.06f, 2.52f, 7.78f, 1.06f, 0.10f},
             {1.95f, 2.52f, 7.92f, 0.86f, 0.10f},
             {2.28f, 2.52f, 8.04f, 0.62f, 0.09f},
             {2.40f, 2.52f, 8.20f, 0.30f, 0.07f}}),
        .m_fin = drawing.tail(
            {{0.0f, 2.50f, 7.45f, 1.48f, 0.09f},
             {0.0f, 2.75f, 7.72f, 1.34f, 0.10f},
             {0.0f, 3.60f, 8.05f, 1.06f, 0.10f},
             {0.0f, 3.92f, 8.24f, 0.78f, 0.09f},
             {0.0f, 4.04f, 8.44f, 0.40f, 0.07f}})};
    drawing.frame(plan.m_frame, plan.m_fuselage, 1.0f, 2540.0f);
    plan.m_frame.m_boat = std::move(water.m_frame.m_boat);
    plan.m_frame.m_bottom = water.m_frame.m_bottom;
    plan.m_hull = std::move(hull);
    Drawing::measure(plan, plan.m_frame);
    AircraftMeasures& aircraft = plan.m_frame.m_aircraft;
    aircraft.m_propellerRadius = 1.28f;
    plan.m_engine = drawing.at(0.0f, 2.33f, -0.16f);
    plan.m_frame.m_nose = plan.m_engine.z + 0.20f;
    aircraft.m_thrust = plan.m_engine;
    plan.m_frame.m_engine = drawing.at(0.0f, 2.33f, 0.5f);
    plan.m_floor = drawing.at(0.0f, 1.66f, 0.0f).y;
    plan.m_pilot = drawing.at(0.31f, 2.08f, 2.86f);
    plan.m_passenger = drawing.at(-0.31f, 2.08f, 2.86f);
    plan.m_frame.m_boat.m_rudder = {
        .m_middle = {0.0f, -0.25f, plan.m_hull->sheer(0.0f).z}, .m_area = 0.14f, .m_slenderness = 1.6f};
    plan.m_frame.m_boat.m_keel = {
        .m_middle = {0.0f, 0.5f * plan.m_frame.m_bottom, 0.0f}, .m_area = 1.6f, .m_slenderness = 0.2f};
    const auto aside = [&](float place) { return plan.m_wing->shareAside(place); };
    plan.m_wingFlaps = {
        {Part::FLAP_LEFT, aside(0.85f), aside(3.6f), 0.76f}, {Part::AILERON_LEFT, aside(3.7f), aside(6.6f), 0.76f}};
    plan.m_elevator = {Part::ELEVATOR_LEFT, 0.05f, 0.93f, 0.55f};
    plan.m_rudder = {Part::RUDDER, 0.10f, 0.93f, 0.58f};
    const Stations& stations = drawing.stations();
    const Fuselage& cabin = plan.m_fuselage;
    plan.m_doors = {
        {.m_part = Part::DOOR_FRONT_LEFT,
         .m_outline = slantedOf(stations, cabin, {2.98f, 2.26f, 2.44f, 1.72f, 3.08f}),
         .m_windows = {slantedOf(stations, cabin, {2.89f, 2.40f, 2.51f, 2.44f, 3.01f, 0.07f})},
         .m_pivot = sideOf(stations, cabin, 2.30f, 2.2f),
         .m_widest = 1.25f},
        {.m_part = Part::DOOR_REAR_LEFT,
         .m_outline = slantedOf(stations, cabin, {4.10f, 3.06f, 3.06f, 1.72f, 3.04f, 0.16f}),
         .m_windows = {slantedOf(stations, cabin, {3.99f, 3.17f, 3.17f, 2.42f, 2.94f, 0.13f})},
         .m_pivot = sideOf(stations, cabin, 3.08f, 2.2f),
         .m_widest = 1.35f}};
    plan.m_stations = drawing.stations();
    plan.m_wide = drawing.wide();
    return plan;
}

/// The float below the tip of a wing, `aside` from the middle, whose keel is just clear of still water.
BoatHull tipFloatOf(const Stations& stations, float aside) {
    constexpr std::array FLOAT{
        HullKnot{0.00f, 0.06f, 0.56f, 0.05f, 0.50f, 0.44f},
        HullKnot{0.25f, 0.28f, 0.52f, 0.25f, 0.32f, 0.16f},
        HullKnot{0.50f, 0.40f, 0.50f, 0.37f, 0.18f, 0.00f},
        HullKnot{0.72f, 0.41f, 0.52f, 0.38f, 0.18f, 0.00f},
        HullKnot{0.90f, 0.30f, 0.58f, 0.27f, 0.36f, 0.18f},
        HullKnot{1.00f, 0.08f, 0.66f, 0.07f, 0.58f, 0.50f}};
    BoatHull hull = hullOf(FLOAT, stations.along(10.0f), stations.along(6.4f), aside);
    hull.lift(TIP_CLEARANCE);
    return hull;
}

AircraftPlan flyingBoatOf(const VehicleRecipe& recipe) {
    Drawing drawing(recipe, 9.2f, 19.6f);
    drawing.stretchBetween(4.6f, 16.0f);
    constexpr std::array CUTS{
        Cut{0.00f, 0.46f, 1.98f, 1.56f, 1.00f},
        Cut{0.60f, 0.80f, 2.26f, 1.55f, 0.90f, 2.1f},
        Cut{1.50f, 1.08f, 2.50f, 1.54f, 0.80f, 2.2f},
        Cut{2.40f, 1.24f, 2.74f, 1.54f, 0.70f, 2.3f},
        Cut{3.50f, 1.31f, 3.42f, 1.55f, 0.70f, 2.5f},
        Cut{5.00f, 1.32f, 3.56f, 1.56f, 0.70f, 2.6f},
        Cut{9.00f, 1.32f, 3.56f, 1.58f, 0.70f, 2.6f},
        Cut{12.00f, 1.18f, 3.52f, 1.84f, 0.90f, 2.5f},
        Cut{15.00f, 0.80f, 3.42f, 2.28f, 1.50f, 2.3f},
        Cut{17.80f, 0.42f, 3.30f, 2.70f, 2.30f, 2.1f},
        Cut{19.60f, 0.16f, 3.20f, 2.94f, 2.70f, 2.0f}};
    const Fuselage dry = drawing.fuselage(CUTS, 1.56f, 0.45f, 2.94f, 0.18f, 1.55f);
    const float rear = drawing.stations().along(19.55f);
    const float front = drawing.stations().along(0.05f);
    struct Low {
        float m_station = 0.0f;
        /// How wide the chine is against the widest place.
        float m_chine = 1.0f;
        float m_chineHeight = 0.0f;
        float m_keel = 0.0f;
    };
    constexpr std::array LOWS{
        Low{19.55f, 0.80f, 2.80f, 2.72f},
        Low{17.80f, 0.86f, 2.42f, 2.18f},
        Low{15.00f, 0.92f, 1.72f, 1.30f},
        Low{12.00f, 0.96f, 1.08f, 0.62f},
        Low{8.72f, 0.985f, 0.68f, 0.20f},
        Low{8.62f, 0.985f, 0.62f, 0.00f},
        Low{5.00f, 0.985f, 0.62f, 0.00f},
        Low{3.20f, 0.97f, 0.68f, 0.05f},
        Low{1.80f, 0.94f, 0.84f, 0.24f},
        Low{0.80f, 0.90f, 1.04f, 0.58f},
        Low{0.05f, 0.80f, 1.36f, 1.22f}};
    std::vector<HullKnot> knots;
    for (const Low& low : LOWS) {
        const float along = drawing.stations().along(low.m_station);
        const Vec3 side = dry.at(0.0f, along);
        knots.push_back(
            {(along - rear) / (front - rear), side.x, side.y, side.x * low.m_chine, low.m_chineHeight, low.m_keel});
    }
    BoatHull hull = hullOf(knots, rear, front, 0.0f);
    AircraftPlan water{
        .m_fuselage = dry,
        .m_tailplane = Wing({{}, {.m_front = {1.0f, 0.0f, 0.0f}}}),
        .m_fin = Wing({{}, {.m_front = {0.0f, 1.0f, 0.0f}}})};
    drawing.stations().m_lift = -launch(water, hull, loadOf(recipe, 16500.0f));
    AircraftPlan plan{
        .m_fuselage = drawing.fuselage(CUTS, 1.56f, 0.45f, 2.94f, 0.18f, 1.55f),
        .m_wing = drawing.wing(
            {{0.0f, 4.02f, 6.75f, 3.50f, 0.165f, 0.04f},
             {9.20f, 4.04f, 6.75f, 3.50f, 0.160f, 0.04f},
             {13.60f, 4.05f, 7.05f, 3.00f, 0.140f, 0.03f},
             {14.05f, 4.05f, 7.25f, 2.60f, 0.120f, 0.03f},
             {14.25f, 4.05f, 7.65f, 1.80f, 0.080f, 0.03f}},
            0.024f),
        .m_tailplane = drawing.tail(
            {{0.10f, 5.35f, 16.30f, 2.20f, 0.11f},
             {4.90f, 5.35f, 16.75f, 1.62f, 0.11f},
             {5.30f, 5.35f, 16.90f, 1.35f, 0.09f},
             {5.45f, 5.35f, 17.15f, 0.90f, 0.07f}},
            {.m_height = 3.10f, .m_station = 14.10f}),
        .m_fin = drawing.tail(
            {{0.0f, 3.10f, 14.10f, 5.00f, 0.10f},
             {0.0f, 3.90f, 15.10f, 4.10f, 0.12f},
             {0.0f, 7.60f, 16.95f, 2.55f, 0.12f},
             {0.0f, 7.95f, 17.25f, 2.05f, 0.10f},
             {0.0f, 8.08f, 17.60f, 1.30f, 0.07f}})};
    drawing.frame(plan.m_frame, plan.m_fuselage, 1.3f, 16500.0f);
    plan.m_frame.m_boat = std::move(water.m_frame.m_boat);
    plan.m_frame.m_bottom = water.m_frame.m_bottom;
    plan.m_frame.m_sill = plan.m_frame.m_bottom;
    plan.m_hull = std::move(hull);
    plan.m_tipFloat = tipFloatOf(drawing.stations(), plan.m_wing->at(1.0f, 0.0f, true).x - 2.3f);
    std::vector<HullPatch> tips;
    plan.m_tipFloat->addPatches(tips, TIP_PATCHES_ALONG, PATCHES_AROUND);
    mirror(tips);
    std::vector<HullPatch>& patches = plan.m_frame.m_boat.m_patches;
    patches.insert(patches.end(), tips.begin(), tips.end());
    Drawing::measure(plan, plan.m_frame);
    AircraftMeasures& aircraft = plan.m_frame.m_aircraft;
    aircraft.m_propellerRadius = 1.95f;
    plan.m_engine = drawing.at(4.05f, 4.32f, 4.65f);
    aircraft.m_thrust = plan.m_engine;
    aircraft.m_nacelle = nacelleOf(plan.m_engine, 0.55f, 5.0f);
    plan.m_frame.m_engine = plan.m_engine;
    plan.m_floor = drawing.at(0.0f, 1.25f, 0.0f).y;
    plan.m_pilot = drawing.at(0.48f, 2.30f, 3.60f);
    plan.m_passenger = drawing.at(-0.48f, 2.30f, 3.60f);
    plan.m_frame.m_boat.m_rudder = {
        .m_middle = {0.0f, -0.4f, drawing.at(0.0f, 0.0f, 12.0f).z}, .m_area = 0.30f, .m_slenderness = 1.6f};
    plan.m_frame.m_boat.m_keel = {
        .m_middle = {0.0f, 0.5f * plan.m_frame.m_bottom, 0.0f}, .m_area = 5.0f, .m_slenderness = 0.2f};
    const auto aside = [&](float place) { return plan.m_wing->shareAside(place); };
    plan.m_wingFlaps = {
        {Part::FLAP_LEFT, aside(1.6f), aside(8.4f), 0.76f}, {Part::AILERON_LEFT, aside(8.6f), aside(13.2f), 0.76f}};
    plan.m_elevator = {Part::ELEVATOR_LEFT, 0.06f, 0.92f, 0.62f};
    plan.m_rudder = {Part::RUDDER, 0.16f, 0.93f, 0.62f};
    plan.m_stations = drawing.stations();
    plan.m_wide = drawing.wide();
    return plan;
}

}  // namespace

void GearLeg::foldTo(const Vec3& way, const Vec3& axle) noexcept {
    struct Frame {
        Vec3 m_way{};
        Vec3 m_axle{};
        Vec3 m_side{};
    };
    const auto frameOf = [](const Vec3& along, const Vec3& across) {
        const Vec3 first = normalize(along);
        const Vec3 second = normalize(across - first * dot(across, first));
        return Frame{first, second, cross(first, second)};
    };
    const Frame from = frameOf(m_axle - m_hinge, {1.0f, 0.0f, 0.0f});
    const Frame to = frameOf(way, axle);
    const auto turned = [&](const Vec3& vector) {
        return to.m_way * dot(vector, from.m_way) + to.m_axle * dot(vector, from.m_axle) +
               to.m_side * dot(vector, from.m_side);
    };
    const std::array sides{turned({1.0f, 0.0f, 0.0f}), turned({0.0f, 1.0f, 0.0f}), turned({0.0f, 0.0f, 1.0f})};
    const Vec3 twice{sides[1].z - sides[2].y, sides[2].x - sides[0].z, sides[0].y - sides[1].x};
    m_axis = normalize(twice);
    m_fold = std::atan2(length(twice), sides[0].x + sides[1].y + sides[2].z - 1.0f);
}

GearLeg BayPlan::door() const noexcept {
    return {.m_hinge = m_hinge[0], .m_axis = normalize(m_hinge[0] - m_hinge[1]), .m_fold = DOOR_FOLD};
}

float Stations::along(float station) const noexcept {
    const float share = std::clamp((station - m_from) / (m_to - m_from), 0.0f, 1.0f);
    return m_nose - station - share * m_longer;
}

Vec3 Stations::at(float aside, float height, float station) const noexcept {
    return {aside, height + m_lift, along(station)};
}

AircraftPlan aircraftPlanOf(const VehicleRecipe& recipe) {
    switch (recipe.m_body) {
        case BodyStyle::LIGHT_HELICOPTER:
            return lightHelicopterOf(recipe);
        case BodyStyle::TRANSPORT_HELICOPTER:
            return transportHelicopterOf(recipe);
        case BodyStyle::AIRLINER:
            return airlinerOf(recipe);
        case BodyStyle::REGIONAL_AIRLINER:
            return regionalAirlinerOf(recipe);
        case BodyStyle::FIGHTER:
            return fighterOf(recipe);
        case BodyStyle::FLOATPLANE:
            return floatplaneOf(recipe);
        case BodyStyle::FLYING_BOAT:
            return flyingBoatOf(recipe);
        default:
            return twinFighterOf(recipe);
    }
}

}  // namespace MakersDozen::Vehicles
