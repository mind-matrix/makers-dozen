#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "BoatBodies.h"
#include "Pod.h"
#include "Sails.h"
#include "Skin.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};

/// Builds a small yacht with a cabin and a keel.
class SailingYacht final {
public:
    explicit SailingYacht(BoatDraft& boat) :
            m_boat(boat),
            m_plan(boat.m_plan),
            m_hull(boat.m_plan.m_hull),
            m_body(boat[Part::BODY]),
            m_isNear(boat.m_detail.m_hasMarks),
            m_isVarnished(boat.m_recipe.m_hullSkin == HullSkin::VARNISHED),
            m_long(boat.m_plan.m_hull.sheer(1.0f).z / 3.45f) {
    }

    void build() {
        addHull();
        addTopDeck();
        addCabin();
        addSails(m_boat, {.m_mast = metal(Metal::ALUMINIUM), .m_hasSpreaders = true, .m_battens = 4});
        const float foot = m_plan.m_frame.m_boat.m_rudder.m_middle.y - 0.42f;
        addRudder(m_boat, foot, 0.34f, 1.05f, m_isVarnished ? wood(Wood::MAHOGANY) : GEL_COAT);
        addKeel();
        if (m_isNear) {
            addWinches();
        }
        if (m_boat.m_detail.m_hasRods) {
            addRails();
        }
        if (m_isNear) {
            addDeckFittings();
        }
    }

private:
    [[nodiscard]] Dress topsides() const {
        return m_isVarnished ? wood(Wood::MAHOGANY) : Dress{Finish::PAINT};
    }

    [[nodiscard]] Vec3 on(float aside, float place, float above = 0.0f) const {
        return {aside, m_plan.deckAt(aside, place * m_long) + above, place * m_long};
    }

    /// The point of the deck `inwards` of its edge.
    [[nodiscard]] Vec3 besideEdge(float inwards, float place, float above = 0.0f) const {
        return on(m_boat.sheer(place * m_long).x - inwards, place, above);
    }

    void addHull() {
        const std::size_t along = m_boat.pieces(34, 9);
        m_hull.addSides(m_body, {.m_along = along, .m_around = m_boat.pieces(17, 3), .m_dress = topsides()});
        m_hull.addStern(m_body, m_boat.pieces(12, 4), topsides());
        m_hull.addStem(m_body, m_boat.pieces(8, 3), topsides());
        const std::array rail{
            Vec2{-0.024f, -0.010f}, Vec2{0.006f, -0.010f}, Vec2{0.002f, 0.044f}, Vec2{-0.020f, 0.044f}};
        const std::vector<Vec3> line = alongSheer(m_boat, 0.0f, 1.0f, along, 0.0f, 0.0f);
        const bool isTeak = m_boat.m_recipe.m_deck == Deck::TEAK || m_isVarnished;
        const Dress dress = isTeak ? wood(Wood::MAHOGANY) : metal(Metal::ALUMINIUM);
        addBothSides(m_body, [&](MeshDraft& side) { addMoulding(side, line, rail, dress); });
        const std::array stern{line.front(), mirrored(line.front())};
        addMoulding(m_body, stern, rail, dress);
        if (m_isNear) {
            const std::array strip{
                Vec2{-0.003f, -0.012f}, Vec2{0.008f, -0.010f}, Vec2{0.008f, 0.008f}, Vec2{-0.003f, 0.010f}};
            const std::vector<Vec3> low = alongSheer(m_boat, 0.0f, 0.995f, along, 0.0f, -0.10f);
            std::vector<Vec3> onSide;
            for (const Vec3& at : low) {
                onSide.push_back({m_hull.halfWidthAt(at.y, at.z), at.y, at.z});
            }
            addBothSides(m_body, [&](MeshDraft& side) { addMoulding(side, onSide, strip, {Finish::CARGO}); });
        }
    }

    [[nodiscard]] Outline cockpit() const {
        const auto beside = [&](float place, float inwards, float round) {
            return Corner{m_boat.sheer(place * m_long).x - inwards, place * m_long, round};
        };
        Outline outline{beside(-2.95f, 0.34f, 0.06f), beside(-2.2f, 0.32f, 0.0f), beside(-1.02f, 0.38f, 0.06f)};
        for (std::size_t corner = outline.size(); corner-- > 0;) {
            outline.push_back({-outline[corner].m_along, outline[corner].m_up, outline[corner].m_round});
        }
        return outline;
    }

    void addTopDeck() {
        const Outline hole = cockpit();
        const Dress planks = m_boat.m_recipe.m_deck == Deck::TEAK ? wood(Wood::TEAK) : GEL_COAT;
        addDeck(m_boat, m_body, 0.0f, 1.0f, std::array{hole}, planks);
        addCockpit(m_boat, m_body, hole, m_plan.m_floor, GEL_COAT, planks);
        const float bench = m_plan.m_floor + 0.30f;
        addBothSides(m_body, [&](MeshDraft& side) {
            Outline seat{
                {0.27f, hole[0].m_up, 0.02f},
                {0.29f, hole[2].m_up, 0.02f},
                {hole[2].m_along, hole[2].m_up, 0.02f},
                {hole[1].m_along, hole[1].m_up, 0.0f},
                {hole[0].m_along, hole[0].m_up, 0.02f}};
            addSlab(side, m_boat.m_detail, seat, bench, bench - m_plan.m_floor, GEL_COAT, 0.008f);
            if (m_isNear) {
                const float middle = 0.5f * (0.28f + hole[1].m_along);
                for (Corner& corner : seat) {
                    corner.m_along = middle + 0.90f * (corner.m_along - middle);
                    corner.m_up = hole[1].m_up + 0.96f * (corner.m_up - hole[1].m_up);
                }
                addSlab(side, m_boat.m_detail, seat, bench + 0.010f, 0.012f, wood(Wood::TEAK), 0.003f);
            }
            std::vector<Vec3> rim;
            for (const float place : evenly(-2.98f, -0.98f, m_boat.pieces(8, 2))) {
                rim.push_back(besideEdge(0.325f, place, 0.005f));
            }
            const std::array coaming{
                Vec2{-0.045f, -0.02f}, Vec2{0.050f, -0.02f}, Vec2{0.022f, 0.115f}, Vec2{-0.030f, 0.115f}};
            addMoulding(side, rim, coaming, GEL_COAT);
        });
    }

    /// How wide and how high above the deck the cabin is at `place`.
    [[nodiscard]] Vec2 cabinAt(float place) const {
        const float share = std::clamp((place + 0.98f) / 2.75f, 0.0f, 1.0f);
        const float half = std::lerp(0.80f, 0.34f, share * share) * m_boat.sheer(place * m_long).x / 1.225f * 1.06f;
        return {half, std::lerp(0.36f, 0.20f, share)};
    }

    static constexpr std::array CABIN{-0.98f, -0.30f, 0.45f, 1.15f, 1.55f, 1.82f, 1.95f};

    [[nodiscard]] Skin cabinSkin() const {
        std::array<SkinLine, 5> lines{};
        lines[2].m_isCrease = false;
        for (std::size_t cut = 0; cut < CABIN.size(); ++cut) {
            const float place = CABIN[cut];
            const Vec2 size = cabinAt(place);
            const bool isNose = cut + 1 == CABIN.size();
            const float high = isNose ? 0.0f : size.y * (cut + 2 == CABIN.size() ? 0.72f : 1.0f);
            const Vec3 foot = on(size.x, place, -0.004f);
            const float deck = on(0.0f, place).y;
            lines[0].m_points.push_back({0.0f, deck + high + (isNose ? -0.004f : 0.045f), place * m_long});
            lines[1].m_points.push_back({0.62f * size.x, deck + high + (isNose ? -0.006f : 0.022f), place * m_long});
            lines[2].m_points.push_back({0.86f * size.x, deck + high - (isNose ? 0.008f : 0.018f), place * m_long});
            lines[3].m_points.push_back(
                {0.94f * size.x, foot.y + 0.55f * std::max(high - 0.02f, 0.0f), place * m_long});
            lines[4].m_points.push_back(foot);
        }
        return Skin({lines[0], lines[1], lines[2], lines[3], lines[4]});
    }

    void addCabin() {
        const Skin skin = cabinSkin();
        addBothSides(m_body, [&](MeshDraft& side) {
            skin.addTo(side, {.m_along = m_boat.pieces(22, 6), .m_across = m_boat.pieces(3, 1), .m_dress = GEL_COAT});
        });
        std::vector<Vec3> top;
        std::vector<Vec3> foot;
        const float lines = 4.0f;
        for (const float share : evenly(0.0f, lines, m_boat.pieces(12, 4))) {
            const Vec3 at = skin.at(share, 0.0f).m_position;
            top.push_back(at);
            foot.push_back({at.x, on(0.0f, CABIN[0]).y - 0.06f, at.z});
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            side.addStrip(top, foot, {0.0f, 0.0f, -1.0f}, GEL_COAT);
            const auto wall = [&](const Outline& outline, Dress dress, float proud) {
                CutoutMesh mesh = cutoutMesh(m_boat.m_detail, dress, 0.006f, 0.002f);
                mesh.m_cell = std::max(mesh.m_cell, 0.20f);
                mesh.m_hasBack = false;
                addCutout(side, outline, {}, mesh, [&](const Vec2& place) {
                    const SheetPoint face = skin.at(4.0f - place.y, place.x);
                    return face.m_position + face.m_normal * proud;
                });
            };
            wall(
                {{0.35f, 0.62f, 0.10f}, {2.05f, 0.60f, 0.10f}, {2.05f, 1.50f, 0.10f}, {0.35f, 1.52f, 0.10f}},
                {Finish::DARK_GLASS},
                0.005f);
            wall(
                {{2.35f, 0.62f, 0.10f}, {3.55f, 0.66f, 0.10f}, {3.40f, 1.40f, 0.10f}, {2.35f, 1.48f, 0.10f}},
                {Finish::DARK_GLASS},
                0.005f);
        });
        addHatches(skin);
        if (!m_isNear) {
            return;
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            std::vector<Vec3> grip;
            for (const float along : {0.35f, 1.0f, 1.65f, 2.3f, 2.95f}) {
                const Vec3 at = skin.at(1.15f, along).m_position;
                side.addBox(at + UP * 0.016f, {0.012f, 0.026f, 0.030f}, 0.004f, 1, wood(Wood::MAHOGANY));
                grip.push_back(at + UP * 0.044f);
            }
            side.addTube(smoothLine(grip, 3), 0.014f, m_boat.pieces(8), wood(Wood::MAHOGANY));
        });
    }

    void addHatches(const Skin& skin) {
        const Vec3 rear = skin.at(0.0f, 0.0f).m_position;
        const float deck = on(0.0f, CABIN[0]).y - 0.01f;
        const float high = rear.y - deck;
        for (int board = 0; board < 3; ++board) {
            const float each = high / 3.0f;
            const float up = deck + each * (static_cast<float>(board) + 0.5f);
            m_body.addBox(
                {0.0f, up, rear.z - 0.008f},
                {0.265f + 0.012f * static_cast<float>(board), 0.5f * each - 0.003f, 0.014f},
                0.004f,
                m_boat.m_detail.m_edgeSteps,
                wood(Wood::MAHOGANY));
        }
        const float slope = std::atan2(rear.y - skin.at(0.0f, 1.0f).m_position.y, 0.68f * m_long);
        const Quat level = Quat::fromAxisAngle(LEFT, slope);
        const Vec3 lid = skin.at(0.0f, 0.42f).m_position + UP * 0.016f;
        m_body.addBox(lid, {0.31f, 0.026f, 0.33f * m_long}, 0.012f, m_boat.m_detail.m_edgeSteps, GEL_COAT, level);
        if (!m_isNear) {
            return;
        }
        for (const float side : {1.0f, -1.0f}) {
            m_body.addBox(
                {side * 0.292f, 0.5f * (deck + rear.y), rear.z - 0.016f},
                {0.016f, 0.5f * high + 0.01f, 0.022f},
                0.004f,
                1,
                wood(Wood::TEAK));
            m_body.addBox(
                lid + rotate(level, {side * 0.320f, -0.012f, 0.26f * m_long}),
                {0.012f, 0.018f, 0.60f * m_long},
                0.004f,
                1,
                metal(Metal::ALUMINIUM),
                level);
        }
        const Vec3 front = skin.at(0.0f, 3.5f).m_position + UP * 0.010f;
        m_body.addBox(front, {0.22f, 0.022f, 0.21f}, 0.012f, 1, {Finish::TRIM}, level);
        m_body.addBox(front + UP * 0.012f, {0.185f, 0.018f, 0.175f}, 0.010f, 1, {Finish::DARK_GLASS}, level);
    }

    void addKeel() {
        const BladeMeasures& keel = m_plan.m_frame.m_boat.m_keel;
        const float place = keel.m_middle.z;
        const float top = m_hull.bottomAt(0.0f, place) + 0.04f;
        const float foot = keel.m_middle.y - 0.34f;
        const auto cut = [&](float share, float wide, float ahead, float behind) {
            return PodCut{{0.0f, std::lerp(top, foot, share), place - 0.22f * share}, wide, behind, ahead, 2.2f};
        };
        const std::array cuts{
            cut(0.0f, 0.060f, 0.56f, 0.52f),
            cut(0.55f, 0.050f, 0.44f, 0.42f),
            cut(0.86f, 0.080f, 0.40f, 0.42f),
            cut(1.0f, 0.045f, 0.34f, 0.40f)};
        Pod(cuts, 0.02f)
            .addTo(
                m_body, {.m_along = m_boat.pieces(8, 2), .m_around = m_boat.pieces(16, 5), .m_dress = {Finish::CARGO}});
    }

    void addWinches() {
        const std::array drum{
            LathePoint{0.052f, -0.010f},
            LathePoint{0.050f, 0.012f},
            LathePoint{0.036f, 0.022f},
            LathePoint{0.034f, 0.070f},
            LathePoint{0.046f, 0.084f},
            LathePoint{0.044f, 0.100f},
            LathePoint{0.0f, 0.102f}};
        for (const float side : {1.0f, -1.0f}) {
            const Vec3 coaming = besideEdge(0.33f, -1.75f, 0.115f) * Vec3{side, 1.0f, 1.0f};
            m_body.addLathe(coaming, UP, drum, m_boat.pieces(22), {Finish::BRIGHT});
            const Vec3 roof = cabinSkin().at(1.4f, 0.25f).m_position * Vec3{side, 1.0f, 1.0f};
            m_body.addLathe(roof, UP, drum, m_boat.pieces(18), {Finish::BRIGHT});
            const Vec3 track = besideEdge(0.20f, -0.55f, 0.008f) * Vec3{side, 1.0f, 1.0f};
            m_body.addBox(track, {0.012f, 0.010f, 0.42f}, 0.004f, 1, metal(Metal::ALUMINIUM));
            m_body.addBox(track + Vec3{0.0f, 0.026f, 0.10f}, {0.014f, 0.022f, 0.030f}, 0.007f, 1, {Finish::TRIM});
        }
    }

    /// The posts at `places` with two wires between them, and the bent tubes at the bow and at the stern.
    void addRails() {
        const std::size_t around = m_boat.pieces(8);
        const float high = 0.56f;
        const auto post = [&](float place, float above) { return besideEdge(0.055f, place, above); };
        const std::array posts{-1.95f, -0.75f, 0.45f, 1.60f};
        for (const float side : {1.0f, -1.0f}) {
            const Vec3 flip{side, 1.0f, 1.0f};
            for (const float place : posts) {
                addRod(
                    m_body,
                    post(place, -0.01f) * flip,
                    post(place, high) * flip,
                    {0.0125f, 0.010f},
                    around,
                    {Finish::BRIGHT});
            }
            for (const float above : {0.30f, high - 0.01f}) {
                std::vector<Vec3> wire{besideEdge(0.075f, -2.85f, above) * flip};
                for (const float place : posts) {
                    wire.push_back(post(place, above) * flip);
                }
                wire.push_back(besideEdge(0.045f, 2.50f, above) * flip);
                m_body.addTube(wire, 0.0035f, 5, metal(Metal::STEEL));
            }
            const auto bend = [&](float inwards, float place, float above) {
                return besideEdge(inwards, place, above) * flip;
            };
            addRail(
                m_boat,
                m_body,
                {bend(0.045f, 2.50f, -0.005f),
                 bend(0.045f, 2.50f, 0.40f),
                 bend(0.045f, 2.56f, high),
                 bend(0.030f, 3.05f, high + 0.02f),
                 Vec3{side * 0.10f, on(0.0f, 3.32f).y + high + 0.03f, 3.42f * m_long},
                 Vec3{0.0f, on(0.0f, 3.32f).y + high + 0.03f, 3.46f * m_long}});
            addRail(
                m_boat,
                m_body,
                {bend(0.060f, 3.02f, -0.005f), bend(0.050f, 3.04f, 0.30f), bend(0.035f, 3.05f, high + 0.02f)});
            addRail(
                m_boat,
                m_body,
                {bend(0.075f, -2.85f, -0.005f),
                 bend(0.075f, -2.85f, 0.42f),
                 bend(0.080f, -2.92f, high),
                 bend(0.085f, -3.24f, high),
                 bend(0.16f, -3.36f, high),
                 bend(0.46f, -3.37f, high),
                 bend(0.50f, -3.37f, high - 0.10f),
                 bend(0.50f, -3.36f, -0.005f)});
            addRail(
                m_boat, m_body, {bend(0.10f, -3.28f, -0.005f), bend(0.10f, -3.28f, 0.30f), bend(0.10f, -3.29f, high)});
        }
    }

    void addDeckFittings() {
        const auto flip = [](const Vec3& at, float side) { return at * Vec3{side, 1.0f, 1.0f}; };
        for (const float side : {1.0f, -1.0f}) {
            addCleat(m_boat, m_body, flip(besideEdge(0.12f, -3.12f), side));
            addCleat(m_boat, m_body, flip(besideEdge(0.10f, 2.35f), side));
            addCushionedFender(side);
        }
        const Vec3 roller = on(0.0f, 3.36f, 0.018f);
        m_body.addBox(roller, {0.045f, 0.022f, 0.15f}, 0.008f, 1, {Finish::BRIGHT});
        const Vec3 track = m_plan.m_rig.m_sheetFoot - UP * 0.055f;
        const float half = m_boat.sheer(track.z).x - 0.335f;
        m_body.addBox(track, {half, 0.014f, 0.022f}, 0.005f, 1, metal(Metal::ALUMINIUM));
        m_body.addBox(track + UP * 0.034f, {0.032f, 0.026f, 0.030f}, 0.009f, 1, {Finish::TRIM});
        addSideLights(m_boat, m_body, on(0.0f, 3.18f, 0.012f));
    }

    /// A soft bumper that hangs from the wires over the side.
    void addCushionedFender(float side) {
        const float place = -0.15f;
        const Vec3 wire = (besideEdge(0.055f, place - 0.60f, 0.30f) + besideEdge(0.055f, place + 0.60f, 0.30f)) * 0.5f;
        const Vec3 rail = wire * Vec3{side, 1.0f, 1.0f};
        const Vec3 edge = m_boat.sheer(place * m_long) * Vec3{side, 1.0f, 1.0f};
        const Vec3 top{edge.x + side * 0.105f, edge.y - 0.06f, edge.z};
        const std::array rope{
            rail, edge + Vec3{side * 0.012f, 0.050f, 0.0f}, edge + Vec3{side * 0.060f, 0.0f, 0.0f}, top};
        m_body.addTube(smoothLine(rope, 3), 0.005f, 5, own(0x24406E));
        const std::array skin{
            LathePoint{0.0f, -0.03f},
            LathePoint{0.020f, -0.028f},
            LathePoint{0.024f, 0.010f},
            LathePoint{0.082f, 0.070f},
            LathePoint{0.090f, 0.140f},
            LathePoint{0.090f, 0.420f},
            LathePoint{0.080f, 0.490f},
            LathePoint{0.0f, 0.545f}};
        m_body.addSmoothLathe(top, UP * -1.0f, skin, m_boat.pieces(16), own(0xEDEDE8));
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

void addSailingYacht(BoatDraft& boat) {
    SailingYacht(boat).build();
}

}  // namespace MakersDozen::Vehicles
