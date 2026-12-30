#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

#include "BoatBodies.h"
#include "Moulding.h"
#include "Pod.h"
#include "Topsides.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
/// How much higher the deck is in the middle than at its edges.
/// Half the width of the way through between the two consoles.
constexpr float AISLE = 0.23f;
constexpr Dress CARPET = own(0x8E9296);

/// Builds an open motor boat with seats ahead of its windscreen and behind it.
class MotorBoat final {
public:
    explicit MotorBoat(BoatDraft& boat) :
            m_boat(boat),
            m_plan(boat.m_plan),
            m_hull(boat.m_plan.m_hull),
            m_body(boat[Part::BODY]),
            m_isNear(boat.m_detail.m_hasMarks),
            m_isWooden(boat.m_recipe.m_hullSkin == HullSkin::VARNISHED),
            m_hasOutboard(boat.m_recipe.m_motor == BoatMotor::OUTBOARD),
            m_long(boat.m_plan.m_hull.sheer(1.0f).z / 2.9f),
            m_consoleRear(0.34f * m_long),
            m_consoleFront(0.98f * m_long) {
    }

    void build() {
        addHull();
        addTopDeck();
        addRubRail();
        addScreen();
        addDash();
        addSeats();
        addStern();
        const Vec3 foot = m_boat.sheer(-0.35f * m_long, 0.09f, 0.0f);
        addCanopy(
            m_boat,
            {.m_foot = foot, .m_height = m_plan.m_floor + 1.95f, .m_front = 0.40f * m_long, .m_rear = -1.25f * m_long});
        if (m_isNear) {
            addDeckFittings();
        }
    }

private:
    [[nodiscard]] Dress topsides() const {
        return m_isWooden ? wood(Wood::MAHOGANY) : Dress{Finish::PAINT};
    }

    [[nodiscard]] Dress deck() const {
        return m_isWooden ? wood(Wood::MAHOGANY) : GEL_COAT;
    }

    [[nodiscard]] float deckHeight(float aside, float place) const {
        return m_plan.deckAt(aside, place);
    }

    void addHull() {
        const std::size_t along = m_boat.pieces(38, 8);
        const std::size_t around = m_boat.pieces(8, 1);
        m_hull.addSides(
            m_body, {.m_along = along, .m_around = around, .m_first = 0.0f, .m_last = 0.5f, .m_dress = topsides()});
        const Dress bottom = m_isWooden ? Dress{Finish::CARGO} : GEL_COAT;
        m_hull.addSides(
            m_body, {.m_along = along, .m_around = around, .m_first = 0.5f, .m_last = 1.0f, .m_dress = bottom});
        m_hull.addStem(m_body, m_boat.pieces(6, 2), topsides());
        if (!m_isNear) {
            return;
        }
        const std::array spray{
            Vec2{-0.006f, -0.004f}, Vec2{0.030f, -0.012f}, Vec2{0.026f, 0.008f}, Vec2{-0.006f, 0.012f}};
        for (const float around_ : {0.50f, 0.68f, 0.84f}) {
            std::vector<Vec3> line;
            for (const float share : evenly(0.0f, around_ > 0.5f ? 0.86f : 0.97f, m_boat.pieces(18, 6))) {
                line.push_back(m_hull.at(share, around_));
            }
            addBothSides(m_body, [&](MeshDraft& side) { addMoulding(side, line, spray, bottom, 0.8f); });
        }
    }

    /// The room for people, to the left and ahead.
    [[nodiscard]] Outline cockpit() const {
        const auto inside = [&](float place, float inwards) {
            return Corner{m_boat.sheer(place * m_long).x - inwards, place * m_long, 0.05f};
        };
        const float rear = m_hasOutboard ? -2.12f : -1.62f;
        Outline left{
            inside(rear, 0.27f),
            inside(-0.95f, 0.25f),
            {m_boat.sheer(m_consoleRear).x - 0.25f, m_consoleRear, 0.03f},
            {AISLE, m_consoleRear, 0.03f},
            {AISLE, m_consoleFront, 0.03f},
            {m_boat.sheer(m_consoleFront).x - 0.24f, m_consoleFront, 0.04f},
            inside(1.45f, 0.22f),
            inside(1.95f, 0.20f),
            {0.13f, 2.36f * m_long, 0.08f}};
        const std::size_t half = left.size();
        for (std::size_t corner = half; corner-- > 0;) {
            left.push_back({-left[corner].m_along, left[corner].m_up, left[corner].m_round});
        }
        return left;
    }

    /// The well that the outboard motor tips up in.
    [[nodiscard]] Outline well() const {
        const float rear = m_hull.sheer(0.0f).z + 0.004f;
        return {{0.40f, rear, 0.0f}, {0.40f, rear + 0.44f, 0.04f}, {-0.40f, rear + 0.44f, 0.04f}, {-0.40f, rear, 0.0f}};
    }

    void addTopDeck() {
        std::vector<Outline> holes{cockpit()};
        if (m_hasOutboard) {
            Outline cut = well();
            cut[0].m_up += 0.008f;
            cut[3].m_up += 0.008f;
            holes.push_back(cut);
        }
        const Dress planks = m_boat.m_recipe.m_deck == Deck::TEAK && !m_isWooden ? wood(Wood::TEAK) : deck();
        addDeck(m_boat, m_body, 0.0f, 1.0f, holes, planks);
        addCockpit(
            m_boat,
            m_body,
            holes[0],
            m_plan.m_floor,
            deck(),
            m_boat.m_recipe.m_deck == Deck::TEAK || m_isWooden ? wood(Wood::TEAK) : CARPET);
        if (m_boat.m_detail.m_isFar) {
            return;
        }
        const std::array edge{
            Vec2{-0.014f, -0.010f}, Vec2{0.012f, -0.010f}, Vec2{0.012f, 0.012f}, Vec2{-0.014f, 0.012f}};
        std::vector<Vec3> rim;
        const Outline hole = cockpit();
        for (std::size_t corner = 0; corner <= hole.size() / 2; ++corner) {
            const Corner& at = hole[corner % hole.size()];
            if (corner == 2 || corner == 5) {
                if (corner == 2) {
                    addBothSides(m_body, [&](MeshDraft& side) { addMoulding(side, rim, edge, {Finish::CARGO}); });
                }
                rim.clear();
            }
            rim.push_back({at.m_along, deckHeight(at.m_along, at.m_up) + 0.006f, at.m_up});
        }
    }

    void addRubRail() {
        if (!m_boat.m_detail.m_hasRods) {
            return;
        }
        const std::array profile{
            Vec2{-0.008f, -0.034f},
            Vec2{0.018f, -0.034f},
            Vec2{0.030f, -0.012f},
            Vec2{0.024f, 0.012f},
            Vec2{-0.008f, 0.014f}};
        std::vector<Vec3> line = alongSheer(m_boat, 0.0f, 1.0f, m_boat.pieces(30, 8), 0.0f, 0.0f);
        const Dress rubber = m_isWooden ? wood(Wood::MAHOGANY) : Dress{Finish::TRIM};
        addMoulding(m_body, aroundBow(line), profile, rubber);
        if (m_isNear) {
            for (Vec3& at : line) {
                at += Vec3{0.027f, -0.010f, 0.0f};
            }
            addBothSides(m_body, [&](MeshDraft& side) { side.addTube(line, 0.0065f, 6, {Finish::BRIGHT}); });
        }
    }

    void addScreen() {
        const float front = m_consoleFront - 0.10f;
        const auto on = [&](float aside, float place) { return Vec3{aside, deckHeight(aside, place) + 0.006f, place}; };
        const float half = m_boat.sheer(m_consoleRear).x;
        ScreenPlan plan;
        plan.m_foot = {
            on(0.0f, front),
            on(AISLE, front - 0.01f),
            on(0.62f * half, front - 0.08f),
            on(half - 0.20f, front - 0.24f),
            on(half - 0.135f, front - 0.52f),
            on(half - 0.125f, -0.22f * m_long)};
        const std::array<float, 6> rises{0.42f, 0.42f, 0.41f, 0.38f, 0.32f, 0.08f};
        const std::array<float, 6> leans{0.27f, 0.27f, 0.26f, 0.22f, 0.13f, 0.02f};
        for (std::size_t index = 0; index < plan.m_foot.size(); ++index) {
            const Vec3& foot = plan.m_foot[index];
            plan.m_top.push_back(foot + Vec3{-0.05f * std::min(foot.x, 1.0f), rises[index], -leans[index]});
        }
        plan.m_foot[0].y = plan.m_foot[1].y;
        plan.m_top[0].y = plan.m_top[1].y;
        plan.m_posts = {1, 3, 5};
        addWindscreen(m_boat, plan, m_isWooden ? Dress{Finish::BRIGHT} : metal(Metal::ALUMINIUM));
        if (!m_isNear) {
            return;
        }
        const float sill = plan.m_foot[1].y;
        const Outline gate{
            {-AISLE, m_plan.m_floor, 0.02f}, {AISLE, m_plan.m_floor, 0.02f}, {AISLE, sill, 0.0f}, {-AISLE, sill, 0.0f}};
        CutoutMesh door = cutoutMesh(m_boat.m_detail, GEL_COAT, 0.016f);
        door.m_inside = GEL_COAT;
        door.m_cell = 0.4f;
        addCutout(m_body, gate, {}, door, [&](const Vec2& at) { return Vec3{at.x, at.y, front + 0.008f}; });
    }

    void addDash() {
        const Vec3& helm = m_plan.m_helm;
        const float place = m_consoleRear;
        for (const float side : {-1.0f, 1.0f}) {
            const float aside = side * 0.50f;
            const float up = deckHeight(aside, place);
            const std::array cowl{
                PodCut{{aside, up - 0.03f, place - 0.035f}, 0.235f, 0.075f, 0.060f, 4.0f},
                PodCut{{aside, up + 0.01f, place + 0.080f}, 0.245f, 0.085f, 0.050f, 4.0f},
                PodCut{{aside, up + 0.01f, place + 0.260f}, 0.205f, 0.030f, 0.050f, 3.0f}};
            Pod(cowl, 0.006f)
                .addTo(
                    m_body,
                    {.m_along = m_boat.pieces(8, 2),
                     .m_around = m_boat.pieces(22, 6),
                     .m_dress = m_isWooden ? wood(Wood::MAHOGANY) : Dress{Finish::TRIM}});
        }
        addHelm(m_boat, 0.175f, m_isWooden ? wood(Wood::MAHOGANY) : Dress{Finish::TRIM});
        if (!m_isNear) {
            return;
        }
        const float up = deckHeight(helm.x, place);
        const Seating board{{helm.x, up + 0.030f, place - 0.046f}, Quat::fromAxisAngle(LEFT, 0.30f)};
        addPane(m_body, board, 0.150f, 0.034f, {Finish::SCREEN});
        addRod(
            m_body,
            m_plan.m_helm - m_plan.m_helmAxis * 0.14f,
            Vec3{helm.x, up - 0.05f, place + 0.02f},
            {0.045f, 0.055f},
            m_boat.pieces(12),
            {Finish::TRIM});
        const Vec3 box{-m_boat.sheer(0.0f).x + 0.27f, up - 0.13f, 0.02f * m_long};
        m_body.addBox(box, {0.030f, 0.055f, 0.075f}, 0.012f, m_boat.m_detail.m_edgeSteps, {Finish::TRIM});
        const std::array lever{
            box + Vec3{0.030f, 0.0f, 0.0f}, box + Vec3{0.052f, 0.07f, 0.015f}, box + Vec3{0.052f, 0.165f, 0.040f}};
        m_body.addTube(lever, 0.010f, 7, {Finish::BRIGHT});
        addRod(
            m_body,
            lever[2] - LEFT * 0.022f,
            lever[2] + LEFT * 0.022f,
            {0.018f, 0.018f},
            m_boat.pieces(10),
            {Finish::TRIM});
    }

    void addSeats() {
        const float floor = m_plan.m_floor;
        const Vec3& driver = m_plan.m_frame.m_boat.m_crew;
        for (const float side : {-1.0f, 1.0f}) {
            addChair(m_boat, {.m_middle = {side * std::abs(driver.x), driver.y - 0.02f, driver.z}, .m_floor = floor});
        }
        const float rear = m_hasOutboard ? -1.80f * m_long : -1.32f * m_long;
        const float half = m_boat.sheer(rear).x - 0.27f;
        const float seat = floor + 0.40f;
        m_body.addBox(
            {0.0f, 0.5f * (floor + seat - 0.09f), rear},
            {half, 0.5f * (seat - 0.09f - floor), 0.24f},
            0.02f,
            m_boat.m_detail.m_edgeSteps,
            GEL_COAT);
        for (const float side : {-1.0f, 1.0f}) {
            addCushion(m_boat, {side * 0.5f * half, seat - 0.045f, rear + 0.01f}, {0.497f * half, 0.055f, 0.265f});
            addCushion(
                m_boat,
                {side * 0.5f * half, seat + 0.17f, rear - 0.25f},
                {0.497f * half, 0.20f, 0.055f},
                Quat::fromAxisAngle(LEFT, -0.18f));
        }
        addBowSeats(floor);
    }

    /// Cushions at both sides ahead of the consoles, whose backs lean on those.
    void addBowSeats(float floor) {
        const float up = floor + 0.36f;
        const Outline hole = cockpit();
        const Corner& back = hole[5];
        const Corner& middle = hole[6];
        const Corner& front = hole[7];
        const Corner& tip = hole[8];
        const auto heldAt = [&](const Vec2& at, float height) {
            const float share = (height - floor) / (deckHeight(at.x, at.y) - floor);
            const Vec2 foot = m_hull.within(at, floor, m_plan.m_shell);
            return foot + (at - foot) * share;
        };
        const auto seatWith = [&](float smaller, float height) {
            Outline seat;
            for (const auto& [from, to] : {std::pair(back, middle), std::pair(middle, front), std::pair(front, tip)}) {
                for (const float share : {0.0f, 0.25f, 0.5f, 0.75f}) {
                    const float aside = std::lerp(from.m_along, to.m_along, share);
                    seat.push_back({aside - smaller, std::lerp(from.m_up, to.m_up, share), 0.0f});
                }
            }
            const Outline aisle{
                {tip.m_along - smaller, tip.m_up - smaller, 0.0f},
                {0.02f, tip.m_up - smaller, 0.0f},
                {0.02f, front.m_up - 0.10f, 0.03f},
                {std::max(front.m_along - 0.36f, 0.05f), front.m_up - 0.30f, 0.05f},
                {AISLE - 0.02f, back.m_up + 0.16f, 0.04f},
                {AISLE - 0.02f, back.m_up + smaller, 0.03f}};
            seat.insert(seat.end(), aisle.begin(), aisle.end());
            for (Corner& corner : seat) {
                const Vec2 at = heldAt({corner.m_along, corner.m_up}, height);
                corner.m_along = std::max(at.x, 0.02f);
                corner.m_up = at.y;
            }
            std::ranges::reverse(seat);
            return seat;
        };
        const float under = up - 0.085f;
        addBothSides(m_body, [&](MeshDraft& side) {
            addSkirt(side, seatWith(0.0f, under), under, seatWith(0.0f, floor), floor, deck());
            addSlab(side, m_boat.m_detail, seatWith(-0.012f, up), up, 0.085f, {Finish::SEAT}, 0.022f);
        });
        for (const float side : {-1.0f, 1.0f}) {
            const float half = 0.5f * (back.m_along - AISLE);
            addCushion(
                m_boat,
                {side * (AISLE + half), up + 0.185f, back.m_up + 0.075f},
                {half - 0.02f, 0.19f, 0.050f},
                Quat::fromAxisAngle(LEFT, 0.16f));
        }
        if (!m_isNear) {
            return;
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            const std::array pad{
                Vec2{-0.024f, -0.075f}, Vec2{0.010f, -0.085f}, Vec2{0.016f, 0.075f}, Vec2{-0.016f, 0.085f}};
            std::vector<Vec3> line;
            for (const Corner* const corner : {&back, &middle, &front}) {
                const float place = corner->m_up + (corner == &back ? 0.14f : 0.0f);
                const Vec2 at = heldAt({corner->m_along - 0.012f, place}, up + 0.16f);
                line.push_back({at.x, up + 0.16f, at.y});
            }
            addMoulding(side, smoothLine(line, m_boat.pieces(5, 2)), pad, {Finish::SEAT});
        });
    }

    void addStern() {
        const float stern = m_hull.sheer(0.0f).z;
        const std::size_t around = m_boat.pieces(8, 3);
        if (!m_hasOutboard) {
            m_hull.addStern(m_body, around, topsides());
            closeStern(m_hull.sheer(0.0f).x, 0.0f);
            addInboard();
            return;
        }
        const Vec3 corner = m_hull.sheer(0.0f);
        const float notch = m_plan.m_motor.y;
        Outline board;
        for (const float share : evenly(1.0f, 0.0f, around)) {
            const Vec3 at = m_hull.at(0.0f, share);
            board.push_back({at.x, at.y, 0.0f});
        }
        const float edge = deckHeight(0.40f, stern + 0.01f);
        board.push_back({0.40f, edge, 0.0f});
        board.push_back({0.33f, notch, 0.06f});
        const std::size_t half = board.size();
        for (std::size_t point = half; point-- > 1;) {
            board.push_back({-board[point].m_along, board[point].m_up, board[point].m_round});
        }
        CutoutMesh mesh = cutoutMesh(m_boat.m_detail, topsides(), 0.0f, 0.0f);
        mesh.m_cell = 0.5f;
        mesh.m_hasBack = false;
        addCutout(m_body, board, {}, mesh, [&](const Vec2& at) {
            const float lean = (corner.y - at.y) / std::max(corner.y - m_hull.at(0.0f, 1.0f).y, 0.1f);
            return Vec3{at.x, at.y, std::lerp(stern, m_hull.at(0.0f, 1.0f).z, lean)};
        });
        const Outline room = well();
        addCockpit(m_boat, m_body, room, notch - 0.05f, GEL_COAT, GEL_COAT);
        m_body.addBox({0.0f, notch - 0.055f, stern + 0.032f}, {0.335f, 0.055f, 0.026f}, 0.008f, 1, GEL_COAT);
        m_body.addBox({0.0f, notch - 0.16f, stern + 0.012f}, {0.17f, 0.14f, 0.024f}, 0.006f, 1, {Finish::TRIM});
        addOutboard(m_boat);
        addPlatforms(stern);
    }

    /// Fills the gap between the flat upper edge of the stern and the deck, which rises to the middle.
    void closeStern(float half, float inwards) {
        std::vector<Vec3> top;
        std::vector<Vec3> foot;
        const float place = m_hull.sheer(0.0f).z;
        for (const float share : evenly(-1.0f, 1.0f, m_boat.pieces(12, 4))) {
            top.push_back({share * half, deckHeight(share * half, place), place + inwards});
            foot.push_back({share * half, m_hull.sheer(0.0f).y, place + inwards});
        }
        m_body.addStrip(top, foot, {0.0f, 0.0f, -1.0f}, topsides());
    }

    /// Steps at both sides of the motor to bathe from.
    void addPlatforms(float stern) {
        const float half = m_hull.at(0.0f, 0.35f).x;
        const float up = 0.22f;
        addBothSides(m_body, [&](MeshDraft& side) {
            const Outline step{
                {0.42f, stern - 0.30f, 0.08f},
                {half - 0.10f, stern - 0.30f, 0.14f},
                {half, stern + 0.05f, 0.0f},
                {0.38f, stern + 0.05f, 0.0f}};
            addSlab(side, m_boat.m_detail, step, up, 0.055f, GEL_COAT, 0.010f);
            if (m_isNear) {
                Outline mat = step;
                for (Corner& corner : mat) {
                    corner.m_along = 0.5f * (0.40f + half) + 0.84f * (corner.m_along - 0.5f * (0.40f + half));
                    corner.m_up = stern - 0.14f + 0.72f * (corner.m_up - stern + 0.14f);
                }
                addSlab(side, m_boat.m_detail, mat, up + 0.004f, 0.006f, wood(Wood::TEAK), 0.001f);
            }
        });
        if (m_isNear) {
            const float aside = half - 0.10f;
            addRail(
                m_boat,
                m_body,
                {{-aside, up, stern - 0.22f},
                 {-aside, up + 0.18f, stern - 0.24f},
                 {-aside + 0.20f, up + 0.18f, stern - 0.24f},
                 {-aside + 0.20f, up, stern - 0.22f}});
        }
    }

    void addInboard() {
        const float stern = m_hull.sheer(0.0f).z;
        const float half = 0.62f * m_boat.sheer(-2.2f * m_long).x;
        for (const float side : {-1.0f, 1.0f}) {
            const float place = -2.05f * m_long;
            addCushion(
                m_boat,
                {side * 0.5f * half, deckHeight(0.0f, place) + 0.045f, place},
                {0.495f * half, 0.050f, 0.38f * m_long});
        }
        const BoatMeasures& boat = m_plan.m_frame.m_boat;
        const Vec3 screw = boat.m_push - Vec3{0.0f, 0.10f, 0.0f};
        const Vec3 inlet = screw + Vec3{0.0f, 0.16f, 0.95f};
        addRod(m_body, screw, inlet, {0.018f, 0.018f}, m_boat.pieces(8, 4), {Finish::STEEL});
        addPropeller(m_boat, screw, 0.165f);
        const Vec3& blade = boat.m_rudder.m_middle;
        const std::array rudder{
            PodCut{blade + Vec3{0.0f, 0.24f, 0.0f}, 0.014f, 0.10f, 0.06f, 2.0f},
            PodCut{blade + Vec3{0.0f, -0.18f, 0.0f}, 0.010f, 0.08f, 0.05f, 2.0f}};
        Pod(rudder).addTo(
            m_boat[Part::RUDDER], {.m_along = 2, .m_around = m_boat.pieces(10, 4), .m_dress = metal(Metal::ALUMINIUM)});
        if (!m_isNear) {
            return;
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            const std::array pipe{
                LathePoint{0.048f, 0.04f},
                LathePoint{0.048f, -0.045f},
                LathePoint{0.038f, -0.045f},
                LathePoint{0.036f, 0.03f},
                LathePoint{0.0f, 0.03f}};
            side.addLathe({0.62f, 0.16f, stern + 0.02f}, {0.0f, 0.0f, 1.0f}, pipe, m_boat.pieces(18), {Finish::BRIGHT});
        });
    }

    void addDeckFittings() {
        const auto on = [&](float inwards, float place, float above) {
            const Vec3 edge = m_boat.sheer(place * m_long, inwards);
            return Vec3{edge.x, deckHeight(edge.x, edge.z) + above, edge.z};
        };
        for (const float side : {1.0f, -1.0f}) {
            const Vec3 flip{side, 1.0f, 1.0f};
            addRail(
                m_boat,
                m_body,
                {on(0.07f, 1.05f, 0.0f) * flip,
                 on(0.075f, 1.12f, 0.085f) * flip,
                 on(0.075f, 1.60f, 0.125f) * flip,
                 on(0.070f, 2.10f, 0.125f) * flip,
                 on(0.065f, 2.44f, 0.090f) * flip,
                 on(0.075f, 2.50f, 0.0f) * flip});
            addRod(
                m_body,
                on(0.075f, 1.78f, -0.01f) * flip,
                on(0.075f, 1.78f, 0.127f) * flip,
                {0.010f, 0.010f},
                m_boat.pieces(8),
                {Finish::BRIGHT});
            addCleat(m_boat, m_body, on(0.10f, -0.70f, 0.0f) * flip);
            addCleat(m_boat, m_body, on(0.13f, -2.62f, 0.0f) * flip);
        }
        const float bow = 2.62f * m_long;
        addCleat(m_boat, m_body, {0.0f, deckHeight(0.0f, bow), bow - 0.10f}, 1.1f);
        addSideLights(m_boat, m_body, {0.0f, deckHeight(0.0f, bow + 0.10f) + 0.010f, bow + 0.10f});
        const Vec3 pole = on(0.12f, -2.45f, 0.0f);
        addRod(m_body, pole, pole + UP * 0.62f, {0.010f, 0.009f}, m_boat.pieces(8), {Finish::BRIGHT});
        m_body.addBox(pole + UP * 0.64f, {0.018f, 0.028f, 0.018f}, 0.010f, 2, own(0xF4F4EC));
        const std::array eye{
            m_hull.at(0.995f, 0.30f) + Vec3{0.018f, 0.030f, 0.0f},
            m_hull.at(0.995f, 0.30f) + Vec3{0.0f, 0.020f, 0.055f},
            m_hull.at(0.995f, 0.30f) + Vec3{0.0f, -0.045f, 0.040f},
            m_hull.at(0.995f, 0.30f) + Vec3{0.0f, -0.060f, -0.015f}};
        m_body.addTube(smoothLine(eye, 4), 0.008f, 7, {Finish::BRIGHT});
    }

    BoatDraft& m_boat;
    const BoatPlan& m_plan;
    const BoatHull& m_hull;
    MeshDraft& m_body;
    bool m_isNear = false;
    bool m_isWooden = false;
    bool m_hasOutboard = true;
    /// How long it is against the usual one.
    float m_long = 1.0f;
    /// Where the consoles begin and end along the boat.
    float m_consoleRear = 0.34f;
    float m_consoleFront = 0.98f;
};

}  // namespace

void addMotorBoat(BoatDraft& boat) {
    MotorBoat(boat).build();
}

}  // namespace MakersDozen::Vehicles
