#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "BoatBodies.h"
#include "Moulding.h"
#include "Pod.h"
#include "Skin.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 AFT{0.0f, 0.0f, -1.0f};
constexpr std::size_t CUTS = 9;
using Row = std::array<float, CUTS>;

/// The places along the usual jet ski, 3.3 m long, that the lines of its deck have points at.
constexpr Row PLACES{-1.60f, -1.15f, -0.70f, -0.20f, 0.25f, 0.62f, 1.00f, 1.35f, 1.60f};

/// A line of the deck: how far to the left it is, and how high above the still water.
struct DeckLine {
    Row m_aside{};
    Row m_height{};
};

/// From the middle of the bonnet and of what carries the saddle down to the foot wells.
constexpr DeckLine RIDGE{{}, {0.185f, 0.320f, 0.385f, 0.400f, 0.500f, 0.705f, 0.640f, 0.560f, 0.492f}};
constexpr DeckLine CREST{
    {0.200f, 0.170f, 0.160f, 0.150f, 0.160f, 0.175f, 0.130f, 0.070f, 0.010f},
    {0.183f, 0.305f, 0.370f, 0.380f, 0.455f, 0.670f, 0.615f, 0.550f, 0.491f}};
constexpr DeckLine FLANK{
    {0.260f, 0.235f, 0.225f, 0.215f, 0.225f, 0.270f, 0.215f, 0.120f, 0.020f},
    {0.170f, 0.225f, 0.270f, 0.290f, 0.340f, 0.555f, 0.560f, 0.525f, 0.488f}};
constexpr DeckLine WELL_INSIDE{
    {0.290f, 0.262f, 0.252f, 0.246f, 0.255f, 0.330f, 0.280f, 0.165f, 0.030f},
    {0.150f, 0.115f, 0.110f, 0.110f, 0.130f, 0.430f, 0.495f, 0.495f, 0.485f}};
/// From there on, how far inwards of the edge of the hull the lines are, and how far above it.
constexpr DeckLine WELL_OUTSIDE{
    {0.150f, 0.165f, 0.170f, 0.175f, 0.170f, 0.150f, 0.120f, 0.080f, 0.030f},
    {0.010f, -0.040f, -0.060f, -0.095f, -0.120f, 0.075f, 0.105f, 0.070f, 0.010f}};
constexpr DeckLine RAIL_INSIDE{
    {0.105f, 0.115f, 0.120f, 0.125f, 0.125f, 0.115f, 0.090f, 0.055f, 0.020f},
    {0.045f, 0.105f, 0.130f, 0.135f, 0.140f, 0.125f, 0.100f, 0.060f, 0.012f}};
constexpr DeckLine RAIL_OUTSIDE{
    {0.050f, 0.050f, 0.050f, 0.050f, 0.050f, 0.048f, 0.040f, 0.025f, 0.010f},
    {0.040f, 0.090f, 0.112f, 0.118f, 0.122f, 0.105f, 0.075f, 0.040f, 0.010f}};

/// Builds a jet ski with room for a rider and one behind.
class JetSki final {
public:
    explicit JetSki(BoatDraft& boat) :
            m_boat(boat),
            m_plan(boat.m_plan),
            m_hull(boat.m_plan.m_hull),
            m_body(boat[Part::BODY]),
            m_isNear(boat.m_detail.m_hasMarks),
            m_long(boat.m_plan.m_hull.sheer(1.0f).z / 1.65f),
            m_wide(boat.m_plan.m_frame.m_halfWidth / 0.61f),
            m_high(boat.m_plan.m_hull.sheer(0.5f).y - 0.222f) {
    }

    void build() {
        m_hull.addSides(
            m_body, {.m_along = m_boat.pieces(26, 7), .m_around = m_boat.pieces(8, 2), .m_dress = {Finish::CARGO}});
        m_hull.addStern(m_body, m_boat.pieces(8, 2), {Finish::CARGO});
        m_hull.addStem(m_body, m_boat.pieces(6, 2), {Finish::CARGO});
        addDeck();
        addBumper();
        addSaddle();
        addConsole();
        addBars();
        addJet();
        if (m_isNear) {
            addMats();
            addFittings();
        }
        addMirrors();
    }

private:
    /// What is at `place` on the usual jet ski.
    [[nodiscard]] Vec3 at(float aside, float up, float along) const {
        return {aside * m_wide, up + m_high, along * m_long};
    }

    [[nodiscard]] SkinLine within(const DeckLine& line, bool isCrease) const {
        SkinLine made{.m_points = {}, .m_isCrease = isCrease};
        for (std::size_t cut = 0; cut < CUTS; ++cut) {
            made.m_points.push_back(at(line.m_aside[cut], line.m_height[cut], PLACES[cut]));
        }
        return made;
    }

    [[nodiscard]] SkinLine besideEdge(const DeckLine& line, bool isCrease) const {
        SkinLine made{.m_points = {}, .m_isCrease = isCrease};
        for (std::size_t cut = 0; cut < CUTS; ++cut) {
            made.m_points.push_back(m_boat.sheer(PLACES[cut] * m_long, line.m_aside[cut] * m_wide, line.m_height[cut]));
        }
        return made;
    }

    void addSkin(std::vector<SkinLine> lines, std::size_t across, Dress dress) {
        const Skin skin(std::move(lines));
        addBothSides(m_body, [&](MeshDraft& side) {
            skin.addTo(side, {.m_along = m_boat.pieces(34, 8), .m_across = m_boat.pieces(across, 1), .m_dress = dress});
        });
    }

    void addDeck() {
        constexpr DeckLine EDGE{};
        addSkin(
            {within(RIDGE, false), within(CREST, false), within(FLANK, false), within(WELL_INSIDE, true)},
            3,
            {Finish::PAINT});
        addSkin({within(WELL_INSIDE, true), besideEdge(WELL_OUTSIDE, true)}, 3, {Finish::CARGO});
        addSkin(
            {besideEdge(WELL_OUTSIDE, true),
             besideEdge(RAIL_INSIDE, false),
             besideEdge(RAIL_OUTSIDE, false),
             besideEdge(EDGE, true)},
            2,
            {Finish::PAINT});
        std::vector<Vec3> left;
        std::vector<Vec3> right;
        for (const SkinLine& line :
             {within(RIDGE, false),
              within(CREST, false),
              within(FLANK, false),
              within(WELL_INSIDE, false),
              besideEdge(WELL_OUTSIDE, false),
              besideEdge(RAIL_INSIDE, false),
              besideEdge(RAIL_OUTSIDE, false),
              besideEdge(EDGE, false)}) {
            left.push_back(line.m_points.front());
            right.push_back(mirrored(line.m_points.front()));
        }
        const float foot = left.back().y - 0.01f;
        addBothSides(m_body, [&](MeshDraft& side) {
            std::vector<Vec3> low;
            for (const Vec3& point : left) {
                low.push_back({point.x, foot, point.z});
            }
            side.addStrip(left, low, {0.0f, 0.0f, -1.0f}, {Finish::PAINT});
        });
        const Vec3 corner = m_hull.sheer(0.0f);
        const std::array edge{corner, mirrored(corner)};
        const std::array inner{Vec3{corner.x, foot, left.front().z}, Vec3{-corner.x, foot, left.front().z}};
        m_body.addStrip(edge, inner, {0.0f, 1.0f, 0.0f}, {Finish::CARGO});
    }

    void addBumper() {
        if (!m_boat.m_detail.m_hasRods) {
            return;
        }
        const std::array profile{
            Vec2{-0.010f, -0.030f},
            Vec2{0.012f, -0.030f},
            Vec2{0.024f, -0.008f},
            Vec2{0.018f, 0.018f},
            Vec2{-0.010f, 0.020f}};
        std::vector<Vec3> line = alongSheer(m_boat, 0.0f, 1.0f, m_boat.pieces(26, 7), 0.0f, 0.0f);
        addMoulding(m_body, aroundBow(line), profile, {Finish::TRIM});
        const Vec3 corner = line.front();
        const std::array stern{corner + LEFT * 0.012f, mirrored(corner) - LEFT * 0.012f};
        addMoulding(m_body, stern, profile, {Finish::TRIM});
    }

    void addSaddle() {
        const auto cut = [&](float up, float along, float wide, float high, float squareness) {
            return PodCut{at(0.0f, up, along), wide * m_wide, high, 0.115f, squareness};
        };
        const std::array rear{
            cut(0.435f, -1.225f, 0.120f, 0.055f, 2.6f),
            cut(0.480f, -1.120f, 0.175f, 0.085f, 2.8f),
            cut(0.500f, -0.850f, 0.188f, 0.090f, 2.8f),
            cut(0.500f, -0.560f, 0.176f, 0.088f, 2.8f)};
        const std::array front{
            cut(0.455f, -0.600f, 0.178f, 0.092f, 2.8f),
            cut(0.440f, -0.320f, 0.176f, 0.085f, 2.8f),
            cut(0.450f, -0.020f, 0.150f, 0.085f, 2.6f),
            cut(0.500f, 0.220f, 0.128f, 0.085f, 2.4f),
            cut(0.560f, 0.420f, 0.112f, 0.085f, 2.4f)};
        for (const std::span<const PodCut> cuts : {std::span<const PodCut>(rear), std::span<const PodCut>(front)}) {
            const Pod pad(cuts, 0.02f);
            pad.addTo(
                m_body, {.m_along = m_boat.pieces(16, 2), .m_around = m_boat.pieces(26, 6), .m_dress = {Finish::SEAT}});
            if (!m_isNear) {
                continue;
            }
            for (const float around : {0.075f, 0.425f}) {
                std::vector<Vec3> piping;
                for (const float along : evenly(0.03f, 0.97f, m_boat.pieces(14, 5))) {
                    piping.push_back(pad.at(around, along).m_position);
                }
                m_body.addTube(piping, 0.004f, 5, {Finish::PAINT});
            }
        }
        if (m_isNear) {
            const std::array handle{
                at(0.150f, 0.500f, -1.130f),
                at(0.120f, 0.545f, -1.270f),
                at(0.0f, 0.555f, -1.300f),
                at(-0.120f, 0.545f, -1.270f),
                at(-0.150f, 0.500f, -1.130f)};
            m_body.addTube(smoothLine(handle, m_boat.pieces(5, 2)), 0.015f, m_boat.pieces(10), {Finish::TRIM});
        }
    }

    void addConsole() {
        const std::array cuts{
            PodCut{at(0.0f, 0.600f, 0.370f), 0.105f, 0.055f, 0.140f, 2.6f},
            PodCut{at(0.0f, 0.665f, 0.500f), 0.140f, 0.080f, 0.120f, 2.8f},
            PodCut{at(0.0f, 0.690f, 0.640f), 0.150f, 0.075f, 0.110f, 2.8f},
            PodCut{at(0.0f, 0.665f, 0.820f), 0.120f, 0.040f, 0.090f, 2.6f},
            PodCut{at(0.0f, 0.615f, 0.980f), 0.060f, 0.022f, 0.060f, 2.4f}};
        Pod(cuts, 0.01f)
            .addTo(
                m_body, {.m_along = m_boat.pieces(16, 4), .m_around = m_boat.pieces(24, 6), .m_dress = {Finish::TRIM}});
        if (!m_isNear) {
            return;
        }
        const Seating dial{at(0.0f, 0.758f, 0.500f), Quat::fromAxisAngle(LEFT, 0.95f)};
        addPane(m_body, dial, 0.062f, 0.036f, {Finish::SCREEN});
        addBothSides(m_body, [&](MeshDraft& side) {
            const Outline blade{
                {0.06f, 0.0f, 0.01f}, {0.17f, 0.0f, 0.01f}, {0.13f, 0.030f, 0.01f}, {0.07f, 0.040f, 0.01f}};
            addCutout(side, blade, {}, cutoutMesh(m_boat.m_detail, {Finish::DARK_GLASS}), [&](const Vec2& place) {
                return at(place.x, 0.742f + 0.7f * place.y, 0.700f - 0.5f * place.y);
            });
        });
    }

    void addBars() {
        MeshDraft& bars = m_boat[Part::STEERING_WHEEL];
        const Vec3& middle = m_plan.m_helm;
        const Vec3& axis = m_plan.m_helmAxis;
        const Vec3 ahead = normalize(cross(LEFT, axis));
        const auto on = [&](float aside, float up, float along) {
            return middle + LEFT * aside + axis * up + ahead * along;
        };
        addRod(
            bars,
            on(0.0f, -0.200f, 0.0f),
            on(0.0f, 0.010f, 0.0f),
            {0.052f, 0.044f},
            m_boat.pieces(14, 5),
            {Finish::TRIM});
        bars.addBox(
            on(0.0f, 0.018f, 0.0f),
            {0.078f, 0.030f, 0.042f},
            0.018f,
            m_boat.m_detail.m_edgeSteps,
            {Finish::TRIM},
            Quat::fromAxisAngle(LEFT, -std::asin(axis.z)));
        const std::array line{
            on(-0.365f, 0.040f, -0.075f),
            on(-0.230f, 0.055f, -0.030f),
            on(-0.080f, 0.022f, 0.0f),
            on(0.080f, 0.022f, 0.0f),
            on(0.230f, 0.055f, -0.030f),
            on(0.365f, 0.040f, -0.075f)};
        bars.addTube(smoothLine(line, m_boat.pieces(5, 1)), 0.013f, m_boat.pieces(10, 4), {Finish::TRIM});
        for (const float side : {1.0f, -1.0f}) {
            addRod(
                bars,
                on(side * 0.255f, 0.054f, -0.036f),
                on(side * 0.372f, 0.039f, -0.077f),
                {0.0175f, 0.0175f},
                m_boat.pieces(12, 4),
                {Finish::RUBBER});
            if (!m_isNear) {
                continue;
            }
            bars.addBox(on(side * 0.215f, 0.052f, -0.022f), {0.030f, 0.020f, 0.022f}, 0.008f, 1, {Finish::TRIM});
            const std::array lever{
                on(side * 0.225f, 0.048f, 0.010f),
                on(side * 0.285f, 0.050f, 0.022f),
                on(side * 0.350f, 0.042f, 0.000f)};
            bars.addTube(smoothLine(lever, 4), 0.007f, 6, side < 0.0f ? own(0xB01C1C) : Dress{Finish::STEEL});
        }
    }

    void addJet() {
        const Vec3 throat = m_plan.m_frame.m_boat.m_push;
        const float stern = m_hull.at(0.0f, 0.75f).z;
        const std::array housing{
            LathePoint{0.118f, -0.10f},
            LathePoint{0.118f, 0.02f},
            LathePoint{0.102f, 0.05f},
            LathePoint{0.090f, 0.05f},
            LathePoint{0.084f, -0.02f},
            LathePoint{0.0f, -0.03f}};
        const Vec3 at{0.0f, throat.y, stern};
        MeshDraft& nozzle = m_boat[Part::OUTBOARD];
        if (m_boat.m_detail.m_isFar) {
            const std::array cone{LathePoint{0.118f, 0.0f}, LathePoint{0.058f, 0.19f}, LathePoint{0.0f, 0.19f}};
            nozzle.addLathe(at, AFT, cone, m_boat.pieces(20, 6), {Finish::TRIM});
            return;
        }
        m_body.addLathe(at, AFT, housing, m_boat.pieces(22, 8), {Finish::TRIM});
        const std::array pipe{
            LathePoint{0.086f, 0.0f},
            LathePoint{0.078f, 0.10f},
            LathePoint{0.062f, 0.17f},
            LathePoint{0.054f, 0.17f},
            LathePoint{0.058f, 0.08f},
            LathePoint{0.0f, 0.06f}};
        nozzle.addLathe(at + AFT * 0.02f, AFT, pipe, m_boat.pieces(20, 7), {Finish::STEEL});
        if (!m_isNear) {
            return;
        }
        for (const float up : {0.095f, -0.095f}) {
            nozzle.addBox(at + Vec3{0.0f, 0.9f * up, -0.055f}, {0.016f, 0.012f, 0.035f}, 0.005f, 1, {Finish::STEEL});
        }
        const std::array hook{
            Vec3{0.040f, 0.150f + m_high, stern - 0.012f},
            Vec3{0.034f, 0.150f + m_high, stern - 0.060f},
            Vec3{-0.034f, 0.150f + m_high, stern - 0.060f},
            Vec3{-0.040f, 0.150f + m_high, stern - 0.012f}};
        m_body.addTube(smoothLine(hook, 4), 0.008f, 7, {Finish::BRIGHT});
        m_body.addBox({0.0f, 0.145f + m_high, stern + 0.01f}, {0.060f, 0.025f, 0.030f}, 0.006f, 1, {Finish::TRIM});
    }

    void addMats() {
        addBothSides(m_body, [&](MeshDraft& side) {
            const auto place = [&](float across, float along) {
                const float cut = along * 3.6f + 0.25f;
                const Skin well({within(WELL_INSIDE, true), besideEdge(WELL_OUTSIDE, true)});
                const SheetPoint face = well.at(std::lerp(0.06f, 0.94f, across), cut);
                return SheetPoint{
                    .m_position = face.m_position + face.m_normal * 0.004f,
                    .m_normal = face.m_normal,
                    .m_place = {0.2f * across, 1.6f * along}};
            };
            side.add(Sheet{evenly(0.0f, 1.0f, 3), evenly(0.0f, 1.0f, m_boat.pieces(18, 6)), place}, {Finish::RUBBER});
        });
    }

    void addFittings() {
        const Vec3 bow = m_hull.sheer(0.985f);
        const std::array eye{
            Vec3{0.026f, bow.y - 0.055f, bow.z - 0.030f},
            Vec3{0.018f, bow.y - 0.052f, bow.z + 0.050f},
            Vec3{-0.018f, bow.y - 0.052f, bow.z + 0.050f},
            Vec3{-0.026f, bow.y - 0.055f, bow.z - 0.030f}};
        m_body.addTube(smoothLine(eye, 4), 0.007f, 7, {Finish::BRIGHT});
        const Skin bonnet(
            {within(RIDGE, false), within(CREST, false), within(FLANK, false), within(WELL_INSIDE, true)});
        const auto lay = [&](const Outline& outline, Dress dress, float proud) {
            addBothSides(m_body, [&](MeshDraft& side) {
                CutoutMesh mesh = cutoutMesh(m_boat.m_detail, dress, 0.006f, 0.002f);
                mesh.m_cell = 0.22f;
                mesh.m_hasBack = false;
                addCutout(side, outline, {}, mesh, [&](const Vec2& place) {
                    const SheetPoint face = bonnet.at(place.y, place.x);
                    return face.m_position + face.m_normal * proud;
                });
            });
        };
        lay({{5.15f, 1.30f, 0.05f}, {6.70f, 1.45f, 0.10f}, {6.95f, 1.75f, 0.10f}, {5.35f, 2.15f, 0.10f}},
            {Finish::TRIM},
            0.003f);
        lay({{5.55f, 0.18f, 0.03f}, {7.10f, 0.12f, 0.03f}, {7.10f, 0.34f, 0.03f}, {5.55f, 0.62f, 0.05f}},
            {Finish::CARGO},
            0.004f);
        addBothSides(m_body, [&](MeshDraft& side) {
            for (const float along : {0.16f, 0.24f}) {
                const SheetPoint face = m_hull.faceAt(along, 0.34f);
                addBolt(side, m_boat.m_detail, face.m_position, face.m_normal, 0.010f, {Finish::BRIGHT});
            }
            const SheetPoint fin = m_hull.faceAt(0.20f, 0.43f);
            side.addBox(
                fin.m_position + fin.m_normal * 0.020f,
                {0.034f, 0.016f, 0.33f},
                0.012f,
                m_boat.m_detail.m_edgeSteps,
                {Finish::TRIM});
        });
    }

    void addMirrors() {
        const Vec3 foot = m_plan.m_helm + Vec3{0.215f * m_wide, -0.175f, 0.36f * m_long};
        const Vec3 middle = foot + Vec3{0.090f, 0.090f, -0.030f};
        MeshDraft mirror;
        const std::array stalk{
            PodCut{foot - Vec3{0.04f, 0.03f, 0.0f}, 0.030f, 0.055f, 0.055f, 2.4f},
            PodCut{foot + Vec3{0.050f, 0.050f, -0.010f}, 0.012f, 0.030f, 0.030f, 2.2f}};
        Pod(stalk).addTo(
            mirror, {.m_along = m_boat.pieces(4, 2), .m_around = m_boat.pieces(12, 4), .m_dress = {Finish::TRIM}});
        const std::array shell{
            PodCut{middle + Vec3{0.0f, 0.0f, -0.026f}, 0.092f, 0.042f, 0.046f, 3.4f},
            PodCut{middle + Vec3{-0.004f, 0.0f, 0.004f}, 0.090f, 0.040f, 0.044f, 3.2f},
            PodCut{middle + Vec3{-0.020f, -0.002f, 0.050f}, 0.062f, 0.016f, 0.026f, 2.6f}};
        Pod(shell, 0.008f)
            .addTo(
                mirror, {.m_along = m_boat.pieces(6, 2), .m_around = m_boat.pieces(20, 6), .m_dress = {Finish::TRIM}});
        if (m_isNear) {
            const Seating glass{middle - Vec3{0.0f, 0.002f, 0.035f}, {}};
            addPad(mirror, glass, {0.082f, 0.036f, 0.001f, 1.0f, 3.4f}, m_boat.pieces(20), {Finish::MIRROR});
        }
        m_boat[Part::MIRROR_LEFT].append(mirror);
        m_boat[Part::MIRROR_RIGHT].appendMirrored(mirror);
    }

    BoatDraft& m_boat;
    const BoatPlan& m_plan;
    const BoatHull& m_hull;
    MeshDraft& m_body;
    bool m_isNear = false;
    /// How long, wide and high it is against the usual one.
    float m_long = 1.0f;
    float m_wide = 1.0f;
    float m_high = 0.0f;
};

}  // namespace

void addJetSki(BoatDraft& boat) {
    JetSki(boat).build();
}

}  // namespace MakersDozen::Vehicles
