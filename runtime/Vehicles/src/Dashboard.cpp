#include "Dashboard.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <numbers>
#include <span>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Loft.h"
#include "Moulding.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 X{1.0f, 0.0f, 0.0f};
/// What is left between the ends of a dashboard and the sides of the body, which the doors take up.
constexpr float BESIDE_DASH = 0.095f;
/// How far the front edge of a dashboard is behind the windscreen, and below the metal in front of that.
constexpr float BEHIND_SCREEN = 0.012f;
constexpr float BELOW_SCUTTLE = 0.012f;
/// How far the instruments are behind the edge of their hood, and the rest of the face behind that of the pad.
constexpr float GAUGE_DEPTH = 0.056f;
constexpr float FACE_DEPTH = 0.020f;
/// How far the screens lean back.
constexpr float SCREEN_LEAN = 0.22f;
constexpr float FACE_SHADE = 0.85f;
constexpr float KNEE_SHADE = 0.55f;
/// The top of what is between the seats, above the hips, and the most it is above the floor.
constexpr float CONSOLE_ABOVE = 0.045f;
constexpr float CONSOLE_MOST = 0.32f;
/// How far an elbow rests above the hips.
constexpr float ELBOW = 0.115f;

/// How a dashboard is shaped. Heights are measured down from its top.
struct DashLook {
    /// How far the hood over the instruments rises, and how far it reaches to each side of their middle.
    float m_hood = 0.048f;
    float m_hoodReach = 0.205f;
    /// Where the strip across the dashboard begins, at its ends and in its middle, and how high the strip is.
    float m_stripAtEnds = 0.088f;
    float m_stripInMiddle = 0.142f;
    float m_stripHeight = 0.030f;
    /// Where the lower edge above the knees is.
    float m_deep = 0.30f;
    Dress m_face{};
    Dress m_strip{};
};

DashLook dashLookOf(CabinKind kind) {
    switch (kind) {
        case CabinKind::SPORT:
            return {0.054f, 0.195f, 0.112f, 0.112f, 0.014f, 0.29f, dressOf(SeatPattern::LEATHER), {Finish::BRIGHT}};
        case CabinKind::RUGGED:
            return {0.044f, 0.215f, 0.118f, 0.118f, 0.046f, 0.32f, dressOf(CabinPattern::PLASTIC), {Finish::BRIGHT}};
        case CabinKind::CAB:
            return {0.050f, 0.215f, 0.150f, 0.150f, 0.014f, 0.34f, dressOf(CabinPattern::PLASTIC), {Finish::TRIM}};
        case CabinKind::CAR:
            break;
    }
    return {.m_face = dressOf(SeatPattern::LEATHER), .m_strip = {Finish::BRIGHT}};
}

float smooth(float from, float to, float value) {
    const float share = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

class DashboardBuilder final {
public:
    DashboardBuilder(
        const InteriorPlan& plan,
        const Hull& hull,
        const Cabin& cabin,
        const ShapeDetail& detail,
        MeshDraft& body,
        MeshDraft& wheel) :
            m_plan(plan),
            m_hull(hull),
            m_cabin(cabin),
            m_isFine(detail.m_hasTrifles),
            m_look(dashLookOf(plan.m_kind)),
            m_half(
                std::min(
                    hull.insideAt(plan.m_dashEdge, plan.m_dashTop - 0.10f),
                    hull.insideAt(plan.m_bulkhead, plan.m_dashTop - 0.10f)) -
                BESIDE_DASH),
            m_consoleHalf(std::min(0.100f, std::abs(plan.m_driver.x) - plan.m_seatHalf - 0.014f)),
            m_consoleTop(std::min(plan.m_driver.y + CONSOLE_ABOVE, plan.m_floor + CONSOLE_MOST)),
            m_body(body),
            m_wheel(wheel) {
    }

    void build() {
        addBoard();
        addInstruments();
        addVents();
        switch (m_plan.m_kind) {
            case CabinKind::CAR:
                addCarMiddle();
                break;
            case CabinKind::SPORT:
                addSportMiddle();
                break;
            case CabinKind::RUGGED:
                addRuggedMiddle();
                break;
            case CabinKind::CAB:
                addCabMiddle();
                break;
        }
        if (m_plan.m_kind != CabinKind::CAB) {
            addConsole();
        }
        addSteeringWheel();
        addColumn();
        if (m_isFine) {
            addGloveBox();
            addPedals();
        }
    }

private:
    /// A place of the dashboard's outline, seen from the side.
    struct Edge {
        float m_up = 0.0f;
        float m_along = 0.0f;
    };

    using Outline = std::function<Edge(float across, std::size_t row)>;

    [[nodiscard]] float hoodAt(float across) const {
        const float away = std::abs(across - m_plan.m_driver.x) / m_look.m_hoodReach;
        return m_look.m_hood * (1.0f - smooth(0.78f, 1.20f, away));
    }

    /// How far the face is behind the edge above it.
    [[nodiscard]] float depthAt(float across) const {
        const float away = std::abs(across - m_plan.m_driver.x) / m_look.m_hoodReach;
        return std::lerp(GAUGE_DEPTH, FACE_DEPTH, smooth(0.76f, 0.86f, away));
    }

    /// How far below the top the strip begins.
    [[nodiscard]] float stripAt(float across) const {
        const float away = std::abs(across) / m_half;
        return std::lerp(m_look.m_stripInMiddle, m_look.m_stripAtEnds, smooth(0.20f, 0.62f, away));
    }

    [[nodiscard]] float frontAt(float across) const {
        return std::max(m_cabin.windscreenFoot(std::abs(across)) - BEHIND_SCREEN, m_plan.m_dashEdge + 0.12f);
    }

    /// The places across the dashboard at which it has points: evenly, and where its hood begins and ends.
    [[nodiscard]] std::vector<float> columns() const {
        constexpr float LEAST_APART = 0.028f;
        std::vector<float> places;
        const std::vector<float> flanks =
            m_isFine ? std::vector{0.76f, 0.86f, 0.98f, 1.20f} : std::vector{0.76f, 0.86f, 1.20f};
        for (const float flank : flanks) {
            for (const float side : {-1.0f, 1.0f}) {
                places.push_back(m_plan.m_driver.x + side * flank * m_look.m_hoodReach);
            }
        }
        std::erase_if(places, [this](float place) { return std::abs(place) > m_half - LEAST_APART; });
        const std::size_t keys = places.size();
        for (const float share : evenly(-1.0f, 1.0f, m_isFine ? 18 : 8)) {
            const float place = share * m_half;
            const auto isNear = [place](float key) { return std::abs(key - place) < LEAST_APART; };
            if (std::none_of(places.begin(), places.begin() + static_cast<std::ptrdiff_t>(keys), isNear)) {
                places.push_back(place);
            }
        }
        std::ranges::sort(places);
        return places;
    }

    void addBand(
        const std::vector<float>& places,
        std::span<const std::size_t> rows,
        const Outline& outline,
        Dress dress,
        float shade) {
        const auto place = [&](std::size_t column, std::size_t row) {
            const float across = places[column];
            const Edge edge = outline(across, rows[row]);
            const Vec3 at{across, m_plan.m_dashTop + edge.m_up, edge.m_along};
            return SheetPoint{at, {}, {across, at.y}, shade};
        };
        m_body.add(Loft(places.size(), rows.size(), place).whole(), dress);
    }

    void addBoard() {
        const std::vector<float> places = columns();
        const float edge = m_plan.m_dashEdge;
        const Outline top = [&, edge](float across, std::size_t row) {
            const float front = frontAt(across);
            const float hood = hoodAt(across);
            const float rise = m_hull.coverHeight(across, front) - BELOW_SCUTTLE - m_plan.m_dashTop;
            const std::array outline{
                Edge{rise, front},
                Edge{0.30f * rise, front - 0.045f},
                Edge{0.0f, front - 0.110f},
                Edge{0.45f * hood, std::lerp(front, edge, 0.62f)},
                Edge{hood - 0.002f, edge + 0.045f},
                Edge{hood - 0.008f, edge + 0.012f},
                Edge{hood - 0.022f, edge},
                Edge{hood - 0.030f, edge + 0.006f}};
            return outline[row];
        };
        const Outline face = [&, edge](float across, std::size_t row) {
            const float hood = hoodAt(across);
            const float deep = depthAt(across);
            const std::array outline{
                Edge{hood - 0.030f, edge + 0.006f},
                Edge{0.8f * hood - 0.030f, edge + deep},
                Edge{-stripAt(across), edge + 0.012f + 0.25f * (deep - FACE_DEPTH)},
                Edge{-stripAt(across), edge + 0.012f}};
            return outline[row];
        };
        const float high = m_look.m_stripHeight;
        const Outline strip = [&, edge, high](float across, std::size_t row) {
            const float from = -stripAt(across);
            const std::array outline{
                Edge{from, edge + 0.012f},
                Edge{from - 0.10f * high, edge - 0.002f},
                Edge{from - 0.50f * high, edge - 0.006f},
                Edge{from - 0.90f * high, edge - 0.002f},
                Edge{from - high, edge + 0.012f}};
            return outline[row];
        };
        const Outline knees = [&, edge, high](float across, std::size_t row) {
            const float from = -stripAt(across) - high;
            const float deep = -m_look.m_deep;
            const std::array outline{
                Edge{from, edge + 0.012f},
                Edge{from - 0.018f, edge + 0.004f},
                Edge{0.5f * (from + deep), edge + 0.014f},
                Edge{deep + 0.030f, edge + 0.040f},
                Edge{deep, edge + 0.075f},
                Edge{deep + 0.020f, m_plan.m_bulkhead - 0.002f}};
            return outline[row];
        };
        using Rows = std::vector<std::size_t>;
        const Dress plastic = dressOf(CabinPattern::PLASTIC);
        addBand(places, m_isFine ? Rows{0, 1, 2, 3, 4, 5, 6, 7} : Rows{0, 1, 4, 6, 7}, top, plastic, 1.0f);
        addBand(places, Rows{0, 1}, face, plastic, 0.4f);
        addBand(places, Rows{1, 2}, face, m_look.m_face, FACE_SHADE);
        addBand(places, Rows{2, 3}, face, plastic, FACE_SHADE);
        addBand(places, m_isFine ? Rows{0, 1, 2, 3, 4} : Rows{0, 1, 3, 4}, strip, m_look.m_strip, FACE_SHADE);
        addBand(places, m_isFine ? Rows{0, 1, 2, 3, 4, 5} : Rows{0, 1, 3, 4, 5}, knees, plastic, KNEE_SHADE);
        for (const float side : {-1.0f, 1.0f}) {
            const float across = side * m_half;
            std::vector<Edge> outline;
            for (const std::size_t row : std::array<std::size_t, 4>{0, 2, 4, 6}) {
                outline.push_back(top(across, row));
            }
            for (const std::size_t row : std::array<std::size_t, 2>{1, 2}) {
                outline.push_back(strip(across, row));
            }
            for (const std::size_t row : std::array<std::size_t, 4>{1, 3, 4, 5}) {
                outline.push_back(knees(across, row));
            }
            addEnd(across, side, outline);
        }
    }

    /// Closes an end of the dashboard.
    void addEnd(float across, float side, const std::vector<Edge>& outline) {
        const auto corner = [&](const Edge& edge) {
            ShapeVertex vertex;
            vertex.m_position = {across, m_plan.m_dashTop + edge.m_up, edge.m_along};
            vertex.m_normal = {side, 0.0f, 0.0f};
            vertex.m_finish = Finish::CABIN;
            vertex.m_shade = KNEE_SHADE;
            return vertex;
        };
        const ShapeVertex middle = corner({-0.12f, 0.5f * (m_plan.m_dashEdge + m_plan.m_bulkhead)});
        for (std::size_t index = 0; index < outline.size(); ++index) {
            const ShapeVertex next = corner(outline[(index + 1) % outline.size()]);
            m_body.addTriangle(middle, corner(outline[index]), next);
        }
    }

    /// Where something sits on the face of the dashboard, `down` below its top and `out` in front of the edge.
    [[nodiscard]] Seating onFace(float across, float down, float out, float lean = 0.0f) const {
        return {{across, m_plan.m_dashTop - down, m_plan.m_dashEdge - out}, Quat::fromAxisAngle(X, lean)};
    }

    void addInstruments() {
        const float across = m_plan.m_driver.x;
        const float high = 0.8f * m_look.m_hood - 0.030f;
        const float low = -std::min(stripAt(across), 0.105f);
        const float reach = 0.72f * m_look.m_hoodReach;
        const float lean = std::atan2(0.75f * (GAUGE_DEPTH - FACE_DEPTH) - 0.0f, high - low);
        const float halfHigh = 0.42f * (high - low);
        const Seating seating = onFace(across, -0.5f * (high + low), 0.004f - 0.5f * (GAUGE_DEPTH + 0.021f), lean);
        addPane(m_body, seating, reach, 0.47f * (high - low), {Finish::DARK_GLASS});
        addPane(
            m_body,
            {seating.at({0.0f, 0.0f, -0.001f}), seating.m_turn},
            0.94f * reach,
            halfHigh,
            dressOf(ScreenPattern::GAUGES));
    }

    /// The openings at both ends of the dashboard, and those at the foot of the windscreen.
    void addVents() {
        const std::size_t slats = m_isFine ? 4 : 2;
        const float down = 0.5f * (stripAt(m_half) + 0.030f);
        const float halfHigh = std::min(0.5f * (stripAt(m_half) - 0.030f) - 0.008f, 0.026f);
        for (const float side : {-1.0f, 1.0f}) {
            const float beside =
                side * m_plan.m_driver.x > 0.0f ? std::abs(m_plan.m_driver.x) + 1.0f * m_look.m_hoodReach : 0.0f;
            const float halfWide = std::clamp(0.5f * (m_half - 0.020f - beside), 0.030f, 0.060f);
            const Seating seating = onFace(side * (m_half - 0.020f - halfWide), down, 0.002f - FACE_DEPTH);
            if (m_plan.m_kind == CabinKind::SPORT) {
                addRoundVent(m_body, seating, std::min(halfWide, 0.033f), m_isFine ? 20 : 10);
            } else {
                addVent(m_body, seating, halfWide, halfHigh, slats, m_isFine);
            }
            if (m_isFine) {
                const float across = side * (m_half - 0.11f);
                const Seating demister{
                    {across, m_plan.m_dashTop + 0.0025f, frontAt(across) - 0.070f},
                    Quat::fromAxisAngle(X, 0.25f * TURN)};
                addVent(m_body, demister, 0.060f, 0.012f, 3, false);
            }
        }
    }

    /// The screen in the middle, in a frame of black glass.
    void addTouchScreen(float down, float out, float halfWide, float halfHigh) {
        const Seating seating = onFace(0.0f, down, out, SCREEN_LEAN);
        m_body.addBox(
            seating.at({0.0f, 0.0f, 0.009f}),
            {halfWide + 0.010f, halfHigh + 0.010f, 0.009f},
            m_isFine ? 0.006f : 0.0f,
            1,
            {Finish::DARK_GLASS},
            seating.m_turn);
        addPane(
            m_body,
            {seating.at({0.0f, 0.0f, -0.0012f}), seating.m_turn},
            halfWide,
            halfHigh,
            dressOf(ScreenPattern::MAP));
        const float deep = 0.5f * (out + FACE_DEPTH);
        m_body.addBox(
            seating.at({0.0f, -0.3f * halfHigh, 0.018f + deep}),
            {0.6f * halfWide, 0.5f * halfHigh, deep},
            0.0f,
            1,
            {Finish::TRIM},
            seating.m_turn,
            0.4f);
    }

    void addCarMiddle() {
        addTouchScreen(0.058f, 0.018f, 0.118f, 0.066f);
        const float down = m_look.m_stripInMiddle + m_look.m_stripHeight + 0.034f;
        const Seating box = onFace(0.0f, down, 0.004f);
        m_body.addBox(
            box.at({0.0f, 0.0f, 0.020f}),
            {0.138f, 0.032f, 0.030f},
            m_isFine ? 0.012f : 0.0f,
            1,
            dressOf(CabinPattern::PLASTIC),
            {},
            FACE_SHADE);
        for (const float side : {-1.0f, 1.0f}) {
            const Seating vent{box.at({side * 0.064f, -0.008f, -0.0105f}), {}};
            addVent(m_body, vent, 0.056f, 0.014f, m_isFine ? 3 : 2, m_isFine);
        }
        addButtons(box.at({0.0f, 0.018f, -0.011f}), 0.108f, 9);
    }

    void addSportMiddle() {
        for (const float across : {-0.080f, 0.0f, 0.080f}) {
            addRoundVent(m_body, onFace(across, 0.062f, 0.002f - FACE_DEPTH), 0.032f, m_isFine ? 20 : 10);
        }
        const float down = m_look.m_stripInMiddle + m_look.m_stripHeight;
        const Seating stack = onFace(0.0f, down + 0.085f, 0.006f, 0.10f);
        m_body.addBox(
            stack.at({0.0f, 0.0f, 0.030f}),
            {0.118f, 0.090f, 0.030f},
            m_isFine ? 0.012f : 0.0f,
            1,
            dressOf(CabinPattern::PLASTIC),
            stack.m_turn,
            FACE_SHADE);
        addPane(m_body, {stack.at({0.0f, 0.028f, -0.0010f}), stack.m_turn}, 0.108f, 0.050f, {Finish::DARK_GLASS});
        addPane(
            m_body, {stack.at({0.0f, 0.028f, -0.0020f}), stack.m_turn}, 0.092f, 0.042f, dressOf(ScreenPattern::MAP));
        for (const float across : {-0.070f, 0.0f, 0.070f}) {
            addKnob(m_body, {stack.at({across, -0.052f, 0.0f}), stack.m_turn}, 0.022f, m_isFine ? 20 : 10);
        }
    }

    void addRuggedMiddle() {
        addTouchScreen(0.050f, 0.016f, 0.112f, 0.062f);
        for (const float side : {-1.0f, 1.0f}) {
            const Seating vent = onFace(side * 0.158f, 0.074f, 0.002f - FACE_DEPTH);
            addVent(m_body, vent, 0.022f, 0.036f, m_isFine ? 5 : 3, m_isFine);
        }
        const float down = m_look.m_stripInMiddle + m_look.m_stripHeight + 0.045f;
        const Seating stack = onFace(0.0f, down, 0.004f);
        m_body.addBox(
            stack.at({0.0f, 0.0f, 0.022f}),
            {0.150f, 0.040f, 0.024f},
            m_isFine ? 0.010f : 0.0f,
            1,
            dressOf(CabinPattern::PLASTIC),
            {},
            FACE_SHADE);
        for (const float across : {-0.090f, 0.0f, 0.090f}) {
            addKnob(m_body, {stack.at({across, 0.006f, -0.002f}), {}}, 0.024f, m_isFine ? 20 : 10);
        }
        addButtons(stack.at({0.0f, -0.029f, -0.003f}), 0.110f, 7);
        const float passenger = m_plan.m_passenger.x;
        const Seating grip = onFace(passenger, 0.5f * (m_look.m_stripAtEnds + 0.030f) + 0.005f, 0.0f);
        const std::array handle{
            grip.at({0.115f, 0.0f, 0.020f}),
            grip.at({0.095f, 0.0f, -0.022f}),
            grip.at({-0.095f, 0.0f, -0.022f}),
            grip.at({-0.115f, 0.0f, 0.020f})};
        m_body.addTube(handle, 0.012f, m_isFine ? 8 : 5, {Finish::TRIM});
    }

    void addCabMiddle() {
        addTouchScreen(0.062f, 0.014f, 0.092f, 0.052f);
        for (const float side : {-1.0f, 1.0f}) {
            const Seating vent = onFace(side * 0.140f, 0.075f, 0.002f - FACE_DEPTH);
            addVent(m_body, vent, 0.026f, 0.036f, m_isFine ? 5 : 3, false);
        }
        const float down = m_look.m_stripInMiddle + m_look.m_stripHeight + 0.050f;
        const Seating stack = onFace(0.0f, down, 0.004f);
        for (const float across : {-0.075f, 0.0f, 0.075f}) {
            addKnob(m_body, {stack.at({across, 0.012f, 0.003f}), {}}, 0.022f, m_isFine ? 16 : 10);
        }
        const Seating pod = onFace(0.0f, down + 0.085f, 0.030f, 0.55f);
        m_body.addBox(
            pod.at({0.0f, 0.0f, 0.045f}),
            {0.085f, 0.055f, 0.060f},
            m_isFine ? 0.018f : 0.0f,
            2,
            dressOf(CabinPattern::PLASTIC),
            pod.m_turn,
            FACE_SHADE);
        const Vec3 foot = pod.at({0.0f, 0.005f, -0.012f});
        addGearStick(foot, foot + Vec3{0.0f, 0.105f, -0.085f});
        const float beyond = m_plan.m_passenger.x * 0.95f;
        const Seating cubby = onFace(beyond, 0.075f, 0.001f - FACE_DEPTH);
        addPane(m_body, cubby, 0.150f, 0.034f, {Finish::TRIM}, 0.10f);
        m_body.addBox(
            cubby.at({0.0f, -0.036f, -0.008f}),
            {0.155f, 0.007f, 0.012f},
            0.0f,
            1,
            dressOf(CabinPattern::PLASTIC),
            {},
            FACE_SHADE);
    }

    /// A row of buttons, the middle one with the red triangle of the hazard lights.
    void addButtons(const Vec3& middle, float half, std::size_t count) {
        if (!m_isFine) {
            return;
        }
        const float pitch = 2.0f * half / static_cast<float>(count);
        for (std::size_t button = 0; button < count; ++button) {
            const float across = (static_cast<float>(button) + 0.5f) * pitch - half;
            m_body.addBox(
                middle + Vec3{across, 0.0f, 0.0f}, {0.42f * pitch, 0.0055f, 0.0025f}, 0.0f, 1, {Finish::TRIM});
            if (2 * button + 1 == count) {
                addPane(
                    m_body, {middle + Vec3{across, 0.0f, -0.0028f}, {}}, 0.004f, 0.003f, dressOf(CabinPattern::RED));
            }
        }
    }

    /// A lever with a ball at its end, in a cover of leather.
    void addGearStick(const Vec3& foot, const Vec3& top) {
        const Vec3 way = normalize(top - foot);
        const std::array boot{
            LathePoint{0.046f, -0.004f, 0.5f},
            LathePoint{0.036f, 0.014f},
            LathePoint{0.026f, 0.030f},
            LathePoint{0.011f, 0.050f}};
        m_body.addSmoothLathe(foot, way, boot, m_isFine ? 14 : 8, dressOf(SeatPattern::LEATHER));
        m_body.addTube(std::array{foot + way * 0.045f, top}, 0.0055f, m_isFine ? 8 : 4, {Finish::STEEL});
        const std::array ball{
            LathePoint{0.010f, -0.022f, 0.6f},
            LathePoint{0.021f, -0.010f},
            LathePoint{0.024f, 0.006f},
            LathePoint{0.018f, 0.021f},
            LathePoint{0.0f, 0.026f}};
        m_body.addSmoothLathe(top, way, ball, m_isFine ? 14 : 8, {Finish::TRIM});
    }

    /// What runs from the dashboard between the seats.
    void addConsole() {
        struct Station {
            float m_along = 0.0f;
            float m_top = 0.0f;
            float m_half = 0.0f;
        };
        const bool isRugged = m_plan.m_kind == CabinKind::RUGGED;
        const float half = m_consoleHalf;
        const float top = m_consoleTop;
        const float front = m_plan.m_dashEdge;
        const float under = m_plan.m_dashTop - m_look.m_deep + 0.03f;
        const float flat = std::max(front - (isRugged ? 0.10f : 0.16f), m_plan.m_driver.z + 0.36f);
        const float rear = m_plan.m_driver.z - 0.32f;
        const std::vector<Station> stations{
            {front + 0.050f, under, half + 0.010f},
            {std::lerp(front, flat, 0.35f), std::lerp(under, top, 0.55f), half + 0.006f},
            {flat, top + 0.006f, half},
            {flat - 0.040f, top, half},
            {rear, top, half - 0.004f},
            {rear - 0.012f, top - 0.012f, half - 0.006f},
            {rear - 0.018f, m_plan.m_floor, half - 0.006f}};
        constexpr std::array<std::array<float, 2>, 8> SECTION{
            {{-1.0f, -1.0f},
             {-1.0f, 0.030f},
             {-0.93f, 0.007f},
             {-0.80f, 0.0f},
             {0.80f, 0.0f},
             {0.93f, 0.007f},
             {1.0f, 0.030f},
             {1.0f, -1.0f}}};
        const auto place = [&](std::size_t column, std::size_t row) {
            const Station& station = stations[row];
            const auto [across, below] = SECTION[column];
            const float up = below < 0.0f ? m_plan.m_floor : std::max(station.m_top - below, m_plan.m_floor);
            const float shade = below < 0.0f ? 0.25f : 0.8f;
            return SheetPoint{{across * station.m_half, up, station.m_along}, {}, {}, shade};
        };
        m_body.add(Loft(SECTION.size(), stations.size(), place).whole(), dressOf(CabinPattern::PLASTIC));

        const float along = flat - 0.14f;
        const Vec3 plate{0.0f, top, along};
        m_body.addBox(plate + Vec3{0.0f, 0.001f, 0.0f}, {0.72f * half, 0.003f, 0.105f}, 0.0f, 1, {Finish::DARK_GLASS});
        for (const float side : {-1.0f, 1.0f}) {
            m_body.addBox(
                plate + Vec3{side * 0.76f * half, 0.002f, 0.0f}, {0.0035f, 0.005f, 0.112f}, 0.0f, 1, {Finish::BRIGHT});
        }
        addLevers(plate);
        addArmRest(rear);
        if (m_isFine) {
            for (const float beside : {-0.42f, 0.42f}) {
                addCupHolder({beside * half, top, along - 0.155f});
            }
        }
    }

    void addLevers(const Vec3& plate) {
        const Vec3 foot = plate + Vec3{0.0f, 0.004f, 0.045f};
        switch (m_plan.m_kind) {
            case CabinKind::SPORT: {
                addGearStick(foot, foot + Vec3{0.0f, 0.115f, -0.018f});
                const Vec3 hinge{-0.35f * m_consoleHalf * m_plan.m_side, m_consoleTop - 0.010f, plate.z - 0.045f};
                const Vec3 end = hinge + Vec3{0.0f, 0.060f, -0.170f};
                m_body.addTube(std::array{hinge, end}, 0.009f, m_isFine ? 8 : 4, {Finish::TRIM});
                m_body.addTube(
                    std::array{lerp(hinge, end, 0.42f), end},
                    0.0145f,
                    m_isFine ? 10 : 5,
                    dressOf(SeatPattern::LEATHER));
                break;
            }
            case CabinKind::RUGGED: {
                addGearStick(foot, foot + Vec3{0.0f, 0.140f, -0.020f});
                const Vec3 second = plate + Vec3{0.0f, 0.004f, -0.055f};
                addGearStick(second, second + Vec3{0.0f, 0.075f, -0.010f});
                break;
            }
            case CabinKind::CAR:
            case CabinKind::CAB:
                m_body.addBox(
                    foot + Vec3{0.0f, 0.018f, -0.010f},
                    {0.020f, 0.020f, 0.030f},
                    m_isFine ? 0.009f : 0.0f,
                    2,
                    {Finish::TRIM});
                m_body.addBox(foot + Vec3{0.0f, 0.036f, -0.006f}, {0.014f, 0.004f, 0.014f}, 0.0f, 1, {Finish::BRIGHT});
                break;
        }
    }

    void addCupHolder(const Vec3& middle) {
        constexpr float RADIUS = 0.034f;
        const std::array ring{
            LathePoint{RADIUS + 0.005f, -0.002f},
            LathePoint{RADIUS + 0.004f, 0.004f},
            LathePoint{RADIUS, 0.005f},
            LathePoint{RADIUS - 0.002f, 0.001f, 0.3f}};
        const Vec3 up{0.0f, 1.0f, 0.0f};
        m_body.addSmoothLathe(middle, up, ring, 18, {Finish::BRIGHT});
        const std::array hole{LathePoint{RADIUS, 0.0012f, 0.10f}, LathePoint{0.0f, 0.0012f, 0.05f}};
        m_body.addLathe(middle, up, hole, 18, {Finish::TRIM});
    }

    /// A padded lid at the rear end of the console.
    void addArmRest(float rear) {
        const float high = 0.5f * (m_plan.m_driver.y + ELBOW - m_consoleTop);
        if (high < 0.015f) {
            return;
        }
        const Vec3 middle{0.0f, m_consoleTop + high, rear + 0.125f};
        m_body.addBox(
            middle - Vec3{0.0f, 0.5f * high, 0.0f},
            {0.86f * m_consoleHalf, 0.5f * high, 0.115f},
            0.0f,
            1,
            dressOf(CabinPattern::PLASTIC),
            {},
            0.7f);
        m_body.addBox(
            middle + Vec3{0.0f, 0.4f * high, 0.0f},
            {0.95f * m_consoleHalf, 0.6f * high, 0.124f},
            0.022f,
            m_isFine ? 2 : 1,
            dressOf(SeatPattern::LEATHER));
    }

    void addSteeringWheel() {
        const Seating wheel{m_plan.m_steeringWheel, Quat::fromAxisAngle(X, std::asin(m_plan.m_column.y))};
        const float radius = m_plan.m_wheelRadius;
        const bool isSport = m_plan.m_kind == CabinKind::SPORT;
        const float lowest = isSport ? -0.86f * radius : -radius;
        std::vector<Vec3> rim;
        for (const float angle : evenly(0.0f, TURN, m_isFine ? 52 : 24)) {
            rim.push_back(wheel.at({radius * std::sin(angle), std::max(radius * std::cos(angle), lowest), 0.0f}));
        }
        const float thick = isSport ? 0.0170f : m_plan.m_kind == CabinKind::CAB ? 0.0145f : 0.0160f;
        m_wheel.addTube(rim, thick, m_isFine ? 10 : 6, {Finish::TRIM});

        const bool isRound = isSport || m_plan.m_kind == CabinKind::CAB;
        const PadSize hub{
            .m_halfWide = isSport ? 0.058f : 0.074f,
            .m_halfHigh = isSport ? 0.056f : 0.062f,
            .m_bulge = 0.030f,
            .m_foot = isRound ? 0.95f : 0.66f,
            .m_squareness = isSport ? 2.2f : 3.2f};
        const Seating face{wheel.at({0.0f, 0.004f, 0.004f}), wheel.m_turn};
        addPad(m_wheel, face, hub, m_isFine ? 28 : 14, dressOf(CabinPattern::PLASTIC));
        addPad(
            m_wheel,
            {wheel.at({0.0f, 0.004f, 0.006f}), wheel.m_turn * Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f * TURN)},
            {.m_halfWide = 0.9f * hub.m_halfWide, .m_halfHigh = hub.m_halfHigh, .m_bulge = 0.030f},
            m_isFine ? 16 : 8,
            dressOf(CabinPattern::PLASTIC),
            0.6f);
        addSpokes(wheel, hub, lowest);
        addPad(
            m_wheel,
            {face.at({0.0f, 0.004f, -hub.m_bulge + 0.002f}), wheel.m_turn},
            {.m_halfWide = 0.016f, .m_halfHigh = 0.016f, .m_bulge = 0.005f},
            m_isFine ? 16 : 8,
            {Finish::BRIGHT});
    }

    void addSpokes(const Seating& wheel, const PadSize& hub, float lowest) {
        const float radius = m_plan.m_wheelRadius;
        const bool isSport = m_plan.m_kind == CabinKind::SPORT;
        const bool isCab = m_plan.m_kind == CabinKind::CAB;
        const Dress metal = isSport ? Dress{Finish::STEEL} : isCab ? Dress{Finish::TRIM} : Dress{Finish::BRIGHT};
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 inner{side * (hub.m_halfWide - 0.012f), 0.010f, 0.0f};
            const Vec3 outer{side * (radius - 0.004f), isCab ? -0.030f : 0.012f, 0.004f};
            addBar(
                m_wheel,
                wheel,
                inner,
                outer,
                isSport ? 0.019f : 0.026f,
                0.0075f,
                isSport ? metal : Dress{Finish::TRIM});
            if (!isSport && !isCab) {
                addPane(
                    m_wheel,
                    {wheel.at(lerp(inner, outer, 0.46f) + Vec3{0.0f, 0.0f, -0.0085f}), wheel.m_turn},
                    0.034f,
                    0.019f,
                    {Finish::DARK_GLASS});
            }
            if (m_isFine) {
                for (const float up : {-0.010f, 0.0f, 0.010f}) {
                    m_wheel.addBox(
                        wheel.at(lerp(inner, outer, 0.46f) + Vec3{0.0f, up, -0.0085f}),
                        {0.017f, 0.0032f, 0.0022f},
                        0.0f,
                        1,
                        {Finish::TRIM},
                        wheel.m_turn);
                }
            }
            const Vec3 foot{side * (isCab ? 0.110f : isSport ? 0.026f : 0.020f), 0.0f, 0.004f};
            const float reach = std::sqrt(std::max(radius * radius - foot.x * foot.x, 0.0f));
            const Vec3 end{foot.x, std::max(-reach, lowest) + 0.004f, foot.z};
            addBar(
                m_wheel,
                wheel,
                Vec3{side * 0.6f * std::min(std::abs(foot.x) + 0.012f, 0.050f), -hub.m_halfHigh + 0.012f, 0.002f},
                end,
                isCab ? 0.016f : 0.0085f,
                0.0060f,
                metal);
        }
        if (m_isFine && !isCab) {
            m_wheel.addBox(
                wheel.at({0.0f, lowest, -0.001f}),
                {0.030f, 0.011f, 0.0165f},
                0.007f,
                1,
                {Finish::BRIGHT},
                wheel.m_turn);
        }
    }

    /// The column, its cover and the levers at it.
    void addColumn() {
        const Vec3& middle = m_plan.m_steeringWheel;
        const Vec3& towards = m_plan.m_column;
        const Quat turn = Quat::fromAxisAngle(X, std::asin(towards.y));
        const Vec3 cover = middle - towards * 0.085f;
        m_body.addBox(
            cover, {0.048f, 0.042f, 0.050f}, m_isFine ? 0.018f : 0.0f, 2, dressOf(CabinPattern::PLASTIC), turn, 0.7f);
        const float reach = std::max((m_plan.m_bulkhead - 0.05f - cover.z) / -towards.z, 0.10f);
        m_body.addTube(std::array{cover, cover - towards * reach}, 0.030f, 8, {Finish::TRIM}, 0.4f);
        if (!m_isFine) {
            return;
        }
        for (const float side : {-1.0f, 1.0f}) {
            const Seating stalk{cover, turn};
            const std::array way{
                stalk.at({side * 0.040f, 0.012f, 0.0f}),
                stalk.at({side * 0.105f, 0.022f, -0.004f}),
                stalk.at({side * 0.150f, 0.026f, -0.006f})};
            m_body.addTube(std::span{way}.first(2), 0.0055f, 6, {Finish::TRIM});
            m_body.addTube(std::span{way}.last(2), 0.0085f, 8, {Finish::TRIM});
        }
    }

    /// The lid of the glove box, the upper edge of which follows the strip above it.
    void addGloveBox() {
        const float across = m_plan.m_passenger.x;
        const float half = std::min(0.185f, m_half - std::abs(across) - 0.030f);
        const auto edgeAt = [this](float place) { return stripAt(place) + m_look.m_stripHeight + 0.022f; };
        const float high = edgeAt(across);
        const float low = m_look.m_deep - 0.036f;
        const auto lid = [&](float side, float down) {
            const float below = std::lerp(std::min(edgeAt(across + side * half), low - 0.02f), low, down);
            const float bend = 0.010f * down + 0.018f * down * down;
            const Vec3 at{across + side * half, m_plan.m_dashTop - below, m_plan.m_dashEdge - 0.003f + bend};
            return SheetPoint{at, normalize(Vec3{0.0f, -0.12f - 0.2f * down, -1.0f}), {}, 0.7f};
        };
        const Sheet sheet{evenly(-1.0f, 1.0f, 8), evenly(0.0f, 1.0f, 3), lid};
        m_body.add(sheet, dressOf(CabinPattern::PLASTIC));
        for (const SheetSide side :
             {SheetSide::FIRST_ROW, SheetSide::LAST_ROW, SheetSide::FIRST_COLUMN, SheetSide::LAST_COLUMN}) {
            m_body.addFlange(sheet.border(side), 0.010f, {Finish::TRIM});
        }
        m_body.addBox(
            {across, m_plan.m_dashTop - high - 0.022f, m_plan.m_dashEdge - 0.006f},
            {0.040f, 0.008f, 0.005f},
            0.0f,
            1,
            {Finish::BRIGHT});
    }

    void addPedals() {
        const float along = std::min(m_plan.m_bulkhead - 0.10f, m_plan.m_driver.z + 0.95f);
        const float top = m_plan.m_dashTop - m_look.m_deep + 0.02f;
        const auto addPedal = [&](float across, float up, const Vec3& half, float lean) {
            const Vec3 pad{m_plan.m_driver.x + across, m_plan.m_floor + up, along};
            m_body.addBox(pad, half, 0.004f, 1, {Finish::STEEL}, Quat::fromAxisAngle(X, lean), 0.6f);
            m_body.addTube(
                std::array{pad + Vec3{0.0f, 0.0f, 0.004f}, Vec3{pad.x, top, along + 0.045f}},
                0.006f,
                5,
                {Finish::TRIM},
                0.4f);
        };
        addPedal(-0.125f, 0.115f, {0.022f, 0.062f, 0.006f}, 0.45f);
        const bool hasClutch = m_plan.m_kind != CabinKind::CAR;
        addPedal(-0.025f, 0.165f, {hasClutch ? 0.028f : 0.042f, 0.026f, 0.007f}, 0.35f);
        if (hasClutch) {
            addPedal(0.080f, 0.165f, {0.028f, 0.026f, 0.007f}, 0.35f);
        }
    }

    const InteriorPlan& m_plan;
    const Hull& m_hull;
    const Cabin& m_cabin;
    bool m_isFine = false;
    DashLook m_look{};
    /// How far the dashboard reaches to each side.
    float m_half = 0.0f;
    float m_consoleHalf = 0.0f;
    float m_consoleTop = 0.0f;
    MeshDraft& m_body;
    MeshDraft& m_wheel;
};

}  // namespace

void addDashboard(
    const InteriorPlan& plan,
    const Hull& hull,
    const Cabin& cabin,
    const ShapeDetail& detail,
    ShapeDraft& draft) {
    DashboardBuilder(plan, hull, cabin, detail, draft[Part::BODY].m_solid, draft[Part::STEERING_WHEEL].m_solid).build();
}

}  // namespace MakersDozen::Vehicles
