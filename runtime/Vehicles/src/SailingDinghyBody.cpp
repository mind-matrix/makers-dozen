#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "BoatBodies.h"
#include "Pod.h"
#include "Sails.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
/// How wide the decks at the sides are.
constexpr float SIDE_DECK = 0.25f;

/// Builds an open sailing boat that is righted by its crew.
class SailingDinghy final {
public:
    explicit SailingDinghy(BoatDraft& boat) :
            m_boat(boat),
            m_plan(boat.m_plan),
            m_hull(boat.m_plan.m_hull),
            m_body(boat[Part::BODY]),
            m_isNear(boat.m_detail.m_hasMarks),
            m_isVarnished(boat.m_recipe.m_hullSkin == HullSkin::VARNISHED),
            m_long(boat.m_plan.m_hull.sheer(1.0f).z / 2.4f) {
    }

    void build() {
        addHull();
        addTopDeck();
        addInside();
        addSails(
            m_boat,
            {.m_mast = m_isVarnished ? wood(Wood::SPRUCE) : metal(Metal::ALUMINIUM),
             .m_hasSpreaders = false,
             .m_battens = 4});
        const float foot = m_plan.m_frame.m_boat.m_rudder.m_middle.y - 0.30f;
        addRudder(m_boat, foot, 0.26f, 0.95f, m_isVarnished ? wood(Wood::MAHOGANY) : GEL_COAT);
        addBoard();
        if (m_isNear) {
            addFittings();
        }
    }

private:
    [[nodiscard]] Dress outside() const {
        return m_isVarnished ? wood(Wood::MAHOGANY) : Dress{Finish::PAINT};
    }

    [[nodiscard]] Dress inside() const {
        return m_isVarnished ? wood(Wood::MAHOGANY) : GEL_COAT;
    }

    [[nodiscard]] Dress deck() const {
        if (m_boat.m_recipe.m_deck == Deck::TEAK) {
            return wood(Wood::TEAK);
        }
        return m_isVarnished ? wood(Wood::MAHOGANY) : Dress{Finish::CARGO};
    }

    [[nodiscard]] Outline cockpit() const {
        const auto beside = [&](float place, float inwards, float round) {
            return Corner{m_boat.sheer(place * m_long).x - inwards, place * m_long, round};
        };
        Outline outline{
            beside(-2.02f, 0.24f, 0.10f),
            beside(-1.20f, SIDE_DECK, 0.0f),
            beside(-0.40f, SIDE_DECK, 0.0f),
            beside(0.30f, SIDE_DECK, 0.0f),
            beside(0.92f, SIDE_DECK + 0.02f, 0.12f)};
        for (std::size_t corner = outline.size(); corner-- > 0;) {
            outline.push_back({-outline[corner].m_along, outline[corner].m_up, outline[corner].m_round});
        }
        return outline;
    }

    void addHull() {
        const std::size_t along = m_boat.pieces(28, 8);
        m_hull.addSides(m_body, {.m_along = along, .m_around = m_boat.pieces(15, 3), .m_dress = outside()});
        m_hull.addStern(m_body, m_boat.pieces(12, 4), outside());
        m_hull.addStem(m_body, m_boat.pieces(8, 3), outside());
        if (!m_boat.m_detail.m_hasRods) {
            return;
        }
        const std::array rail{
            Vec2{-0.010f, -0.028f},
            Vec2{0.016f, -0.028f},
            Vec2{0.022f, -0.008f},
            Vec2{0.016f, 0.014f},
            Vec2{-0.010f, 0.016f}};
        const std::vector<Vec3> line = alongSheer(m_boat, 0.0f, 1.0f, along, 0.0f, 0.0f);
        const Dress dress = wood(m_isVarnished ? Wood::SPRUCE : Wood::MAHOGANY);
        addBothSides(m_body, [&](MeshDraft& side) { addMoulding(side, line, rail, dress); });
        const std::array stern{line.front() + LEFT * 0.010f, mirrored(line.front()) - LEFT * 0.010f};
        addMoulding(m_body, stern, rail, dress);
    }

    void addTopDeck() {
        const Outline hole = cockpit();
        addDeck(m_boat, m_body, 0.0f, 1.0f, std::array{hole}, deck());
        std::vector<Vec3> top = rimOf(m_boat, hole);
        for (std::size_t piece = 0; piece + 1 < top.size(); ++piece) {
            const std::array upper{top[piece], top[piece + 1]};
            const std::array lower{upper[0] - UP * 0.13f, upper[1] - UP * 0.13f};
            Vec3 inwards = cross(UP, upper[1] - upper[0]);
            const Vec3 middle{0.0f, upper[0].y, -0.55f * m_long};
            if (dot(inwards, middle - upper[0]) < 0.0f) {
                inwards = inwards * -1.0f;
            }
            m_body.addStrip(upper, lower, inwards, inside(), 0.9f);
            if (!m_boat.m_detail.m_isFar) {
                m_body.addStrip(upper, lower, inwards * -1.0f, inside(), 0.5f);
            }
        }
        if (m_isNear) {
            for (Vec3& at : top) {
                at.y += 0.006f;
            }
            m_body.addTube(top, 0.012f, m_boat.pieces(8, 4), wood(m_isVarnished ? Wood::SPRUCE : Wood::MAHOGANY));
        }
    }

    [[nodiscard]] float widthAt(float up, float place) const {
        return std::max(m_hull.halfWidthAt(up, place) - m_plan.m_shell, 0.05f);
    }

    void addInside() {
        m_hull.addLining(
            m_body,
            {.m_along = m_boat.pieces(20, 6),
             .m_around = m_boat.pieces(7, 2),
             .m_rear = 0.02f,
             .m_front = 0.90f,
             .m_thickness = m_plan.m_shell,
             .m_floor = m_plan.m_floor,
             .m_sides = inside(),
             .m_bottom = m_isVarnished ? wood(Wood::BOARDS) : inside()});
        if (m_boat.m_detail.m_isFar) {
            return;
        }
        const float bulkhead = 1.02f * m_long;
        const float roof = m_plan.deckAt(0.0f, bulkhead) - 0.012f;
        std::vector<Vec3> left;
        std::vector<Vec3> right;
        for (const float up : evenly(roof - m_plan.m_crown, m_plan.m_floor, m_boat.pieces(6, 3))) {
            const float half = widthAt(up, bulkhead) + 0.006f;
            left.push_back({half, up, bulkhead});
            right.push_back({-half, up, bulkhead});
        }
        m_body.addStrip(left, right, {0.0f, 0.0f, -1.0f}, inside(), 0.8f);
        const Dress bench = wood(Wood::MAHOGANY);
        const float seat = m_plan.m_floor + 0.27f;
        const float thwart = -0.12f * m_long;
        m_body.addBox(
            {0.0f, seat, thwart},
            {widthAt(seat, thwart) + 0.008f, 0.012f, 0.11f},
            0.006f,
            m_boat.m_detail.m_edgeSteps,
            bench);
        const std::array slat{
            Vec2{-0.042f, -0.010f}, Vec2{0.042f, -0.010f}, Vec2{0.042f, 0.010f}, Vec2{-0.042f, 0.010f}};
        addBothSides(m_body, [&](MeshDraft& side) {
            for (const float gap : {0.050f, 0.145f, 0.240f}) {
                std::vector<Vec3> line;
                for (const float share : evenly(-2.03f, -0.07f, m_boat.pieces(10, 3))) {
                    const float place = share * m_long;
                    line.push_back({widthAt(seat - 0.014f, place) - gap, seat - 0.004f, place});
                }
                addMoulding(side, line, slat, bench);
            }
        });
        for (const float side : {1.0f, -1.0f}) {
            for (const float place : {-1.75f * m_long, -0.65f * m_long}) {
                const float outer = widthAt(seat - 0.03f, place) + 0.006f;
                m_body.addBox(
                    {side * (outer - 0.16f), seat - 0.028f, place}, {0.16f, 0.015f, 0.018f}, 0.0f, 0, bench, {}, 0.6f);
            }
        }
        m_body.addBox(
            {0.0f, 0.5f * (m_plan.m_floor + seat) - 0.01f, 0.40f * m_long},
            {0.026f, 0.5f * (seat - m_plan.m_floor) + 0.02f, 0.54f * m_long},
            0.008f,
            m_boat.m_detail.m_edgeSteps,
            bench);
        m_body.addBox(
            {0.0f, seat + 0.03f, 0.20f * m_long}, {0.010f, 0.030f, 0.16f}, 0.006f, m_boat.m_detail.m_edgeSteps, bench);
        for (const float place : {-1.30f, -0.70f, 0.62f}) {
            const float half = widthAt(m_plan.m_floor + 0.02f, place * m_long);
            m_body.addBox(
                {0.0f, m_plan.m_floor + 0.008f, place * m_long}, {half, 0.014f, 0.022f}, 0.0f, 0, bench, {}, 0.7f);
        }
    }

    /// The board that keeps the boat from drifting sideways, let down.
    void addBoard() {
        const BladeMeasures& keel = m_plan.m_frame.m_boat.m_keel;
        const float chord = 0.40f;
        const float top = m_plan.m_floor;
        const float foot = keel.m_middle.y - 0.42f;
        const auto cut = [&](float up, float size, float back) {
            return PodCut{{0.0f, up, keel.m_middle.z - back}, 0.010f, 0.5f * size * chord, 0.5f * size * chord, 2.4f};
        };
        const std::array cuts{
            cut(top, 1.05f, 0.0f), cut(std::lerp(top, foot, 0.85f), 0.90f, 0.16f), cut(foot, 0.55f, 0.24f)};
        Pod(cuts).addTo(
            m_body,
            {.m_along = m_boat.pieces(5, 1),
             .m_around = m_boat.pieces(12, 4),
             .m_dress = m_isVarnished ? wood(Wood::MAHOGANY) : GEL_COAT});
    }

    void addFittings() {
        const auto on = [&](float aside, float place) { return Vec3{aside, m_plan.deckAt(aside, place), place}; };
        const Vec3 bow = on(0.0f, 2.05f * m_long);
        addCleat(m_boat, m_body, bow, 0.7f);
        for (const float side : {1.0f, -1.0f}) {
            const float place = 0.10f * m_long;
            const Vec3 at = on(side * (m_boat.sheer(place).x - 0.17f), place);
            m_body.addBox(at + UP * 0.008f, {0.012f, 0.010f, 0.16f}, 0.004f, 1, metal(Metal::ALUMINIUM));
            m_body.addBox(at + Vec3{0.0f, 0.026f, 0.05f}, {0.012f, 0.020f, 0.022f}, 0.006f, 1, {Finish::TRIM});
            const float foot = widthAt(m_plan.m_floor + 0.04f, -0.55f * m_long);
            const std::array strap{
                Vec3{side * 0.40f * foot, m_plan.m_floor + 0.001f, -1.55f * m_long},
                Vec3{side * 0.36f * foot, m_plan.m_floor + 0.075f, -1.00f * m_long},
                Vec3{side * 0.36f * foot, m_plan.m_floor + 0.075f, -0.55f * m_long},
                Vec3{side * 0.30f * foot, m_plan.m_floor + 0.001f, -0.16f * m_long}};
            const std::array band{
                Vec2{-0.022f, -0.002f}, Vec2{0.022f, -0.002f}, Vec2{0.022f, 0.003f}, Vec2{-0.022f, 0.003f}};
            addMoulding(m_body, smoothLine(strap, 4), band, own(0x23262B));
        }
        const Vec3 car = m_plan.m_rig.m_sheetFoot - UP * 0.045f;
        const float half = m_boat.sheer(car.z).x - SIDE_DECK;
        addRod(
            m_body,
            car + LEFT * (half + 0.02f),
            car - LEFT * (half + 0.02f),
            {0.012f, 0.012f},
            m_boat.pieces(8),
            metal(Metal::ALUMINIUM));
        m_body.addBox(car + UP * 0.022f, {0.016f, 0.026f, 0.024f}, 0.007f, 1, {Finish::TRIM});
        addCoil(m_boat, m_body, {0.20f, m_plan.m_floor, car.z + 0.42f}, 0.11f, own(0xE8E4DA));
    }

    BoatDraft& m_boat;
    const BoatPlan& m_plan;
    const BoatHull& m_hull;
    MeshDraft& m_body;
    bool m_isNear = false;
    bool m_isVarnished = false;
    float m_long = 1.0f;
};

}  // namespace

void addSailingDinghy(BoatDraft& boat) {
    SailingDinghy(boat).build();
}

}  // namespace MakersDozen::Vehicles
