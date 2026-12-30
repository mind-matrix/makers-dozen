#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

#include "CycleBodies.h"
#include "CycleChassis.h"
#include "CycleWheels.h"
#include "MakersDozen/Vehicles/Curve.h"
#include "Moulding.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float DISC_RADIUS = 0.130f;
constexpr float REAR_DISC_RADIUS = 0.120f;
constexpr float TUBE_RADIUS = 0.0165f;
/// How far the edge along the middle of a panel is rounded, in metres.
constexpr float SOFT_EDGE = 0.028f;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};

/// Puts the bodywork of a motorcycle for soft ground on its frame.
class DirtBike final {
public:
    DirtBike(CycleDraft& cycle, const CyclePlan& plan) :
            m_cycle(cycle),
            m_plan(plan),
            m_body(cycle[Part::BODY]),
            m_isNear(cycle.m_detail.m_hasMarks),
            m_isFar(cycle.m_detail.m_isFar) {
    }

    void build() {
        addFrame();
        addEngine();
        addTank();
        addSaddle();
        addShrouds();
        addSides();
        addTail();
        addFront();
        addMask();
        addSwingarm(m_cycle, {.m_disc = REAR_DISC_RADIUS, .m_discPlace = -0.082f});
        addHandlebars(m_cycle, m_cycle.onHead(0.0f, 0.060f, 0.012f));
        addHandGuards();
        addMirrors(m_cycle, m_plan, MirrorKind::ROUND, {Finish::TRIM}, metal(Metal::BLACK));
        addPlateHolder(m_cycle, m_plan.m_plateFoot, m_plan.m_plate);
        addLuggage(
            m_cycle,
            m_cycle.at(0.0f, 0.985f, -0.560f),
            m_cycle.at(0.0f, 1.015f, -0.900f),
            m_cycle.at(0.053f, 0.975f, -0.780f),
            0.075f);
    }

private:
    [[nodiscard]] std::vector<Vec3> line(std::initializer_list<Vec3> knots) const {
        std::vector<Vec3> moved;
        for (const Vec3& knot : knots) {
            moved.push_back(m_cycle.at(knot.x, knot.y, knot.z));
        }
        return smoothLine(moved, m_cycle.pieces(4, 1));
    }

    [[nodiscard]] Skin skinOf(std::vector<SkinLine> lines, bool isSteered) const {
        for (SkinLine& line : lines) {
            for (Vec3& point : line.m_points) {
                point = isSteered ? m_cycle.m_space.onHead(point) : m_cycle.at(point.x, point.y, point.z);
            }
        }
        return Skin(std::move(lines));
    }

    /// The two beams from the head to the hinge of the rear arm, the cradle below the engine and what carries the
    /// saddle.
    void addFrame() {
        const std::size_t sides = m_cycle.pieces(12, 3);
        const Dress alloy = metal(Metal::ALUMINIUM);
        m_body.addTube(
            line({{0.0f, 0.900f, 0.385f}, {0.0f, 0.780f, 0.340f}, {0.0f, 0.600f, 0.272f}}), 0.024f, sides, alloy);
        const Outline beam{
            {0.400f, 0.972f, 0.01f},
            {0.250f, 0.932f, 0.05f},
            {0.060f, 0.845f, 0.05f},
            {-0.105f, 0.735f, 0.05f},
            {-0.182f, 0.610f, 0.05f},
            {-0.222f, 0.480f, 0.04f},
            {-0.238f, 0.372f, 0.02f},
            {-0.150f, 0.362f, 0.02f},
            {-0.142f, 0.470f, 0.04f},
            {-0.112f, 0.585f, 0.05f},
            {-0.040f, 0.678f, 0.05f},
            {0.110f, 0.778f, 0.05f},
            {0.270f, 0.858f, 0.05f},
            {0.420f, 0.892f, 0.01f}};
        const Curve out({{-0.24f, 0.092f}, {-0.05f, 0.092f}, {0.15f, 0.072f}, {0.42f, 0.030f}});
        addBothSides(m_body, [&](MeshDraft& side) {
            CutoutMesh mesh = m_cycle.cutout(alloy, 0.022f, 0.004f);
            mesh.m_inside = alloy;
            addPanel(side, m_cycle, beam, {}, mesh, [&](float along, float) { return out.at(along); });
            if (!m_cycle.m_detail.m_hasRods) {
                return;
            }
            side.addTube(
                line(
                    {{0.0f, 0.615f, 0.276f},
                     {0.050f, 0.480f, 0.232f},
                     {0.064f, 0.362f, 0.120f},
                     {0.070f, 0.350f, -0.060f},
                     {0.082f, 0.385f, -0.195f}}),
                TUBE_RADIUS,
                sides,
                alloy);
            side.addTube(
                line({{0.080f, 0.790f, -0.040f}, {0.074f, 0.880f, -0.300f}, {0.066f, 0.938f, -0.640f}}),
                0.0125f,
                sides,
                alloy);
            side.addTube(
                line({{0.079f, 0.590f, -0.142f}, {0.078f, 0.730f, -0.350f}, {0.068f, 0.915f, -0.560f}}),
                0.0115f,
                sides,
                alloy);
            const Vec3& hinge = m_cycle.m_frame.m_cycle.m_rearHinge;
            const Vec3 pivot{m_cycle.at(0.092f, 0.0f, 0.0f).x, hinge.y, hinge.z};
            addBolt(side, m_cycle.m_detail, pivot, LEFT, 0.017f);
            addBolt(side, m_cycle.m_detail, m_cycle.at(0.092f, 0.655f, -0.110f), LEFT, 0.009f);
        });
        if (m_isFar) {
            return;
        }
        const ShellMesh guard{
            .m_columns = m_cycle.pieces(8, 2),
            .m_rows = m_cycle.pieces(12, 3),
            .m_thickness = 0.004f,
            .m_outside = metal(Metal::ALUMINIUM)};
        addShell(m_body, guard, [&](float across, float down) {
            const float side = 2.0f * across - 1.0f;
            const Curve foot({{0.0f, 0.352f}, {0.35f, 0.322f}, {0.62f, 0.338f}, {0.82f, 0.400f}, {1.0f, 0.500f}});
            const Curve along({{0.0f, -0.170f}, {0.62f, 0.140f}, {0.82f, 0.222f}, {1.0f, 0.268f}});
            const float turned = 0.018f * side * side;
            return m_cycle.at(
                side * std::lerp(0.092f, 0.060f, down), foot.at(down) + turned, along.at(down) - turned * down);
        });
        addDamper(m_body, m_cycle.at(0.0f, 0.780f, -0.155f), m_cycle.at(0.0f, 0.425f, -0.262f), m_cycle);
        addRod(
            m_body,
            m_cycle.at(-0.080f, 0.780f, -0.155f),
            m_cycle.at(0.080f, 0.780f, -0.155f),
            {0.012f, 0.012f},
            sides,
            metal(Metal::BLACK));
        addStand(
            m_body,
            m_cycle,
            m_cycle.at(0.104f, 0.388f, -0.205f),
            m_cycle.at(0.146f, 0.352f, -0.520f),
            metal(Metal::BLACK));
    }

    void addEngine() {
        addMotor(
            m_cycle,
            {.m_middle = {0.0f, 0.475f, 0.00f},
             .m_half = {0.105f, 0.115f, 0.160f},
             .m_head = {0.0f, 0.790f, 0.120f},
             .m_halfWide = 0.066f,
             .m_halfDeep = 0.074f,
             .m_fins = 6,
             .m_cover = metal(Metal::ALUMINIUM)});
        addPegs(m_cycle, m_cycle.at(0.106f, 0.0f, 0.0f).x);
        addExhausts(
            m_body,
            m_cycle,
            m_plan,
            0.86f,
            {{-0.012f, 0.730f, 0.175f},
             {-0.028f, 0.708f, 0.280f},
             {-0.078f, 0.610f, 0.318f},
             {-0.122f, 0.560f, 0.245f},
             {-0.130f, 0.595f, 0.110f},
             {-0.118f, 0.650f, -0.060f},
             {-0.094f, 0.700f, -0.220f}});
        if (!m_isNear) {
            return;
        }
        const std::array box{
            PodCut{{0.0f, 0.720f, -0.420f}, 0.050f, 0.080f, 0.080f, 4.0f},
            PodCut{{0.0f, 0.730f, -0.300f}, 0.066f, 0.110f, 0.090f, 4.0f},
            PodCut{{0.0f, 0.780f, -0.190f}, 0.060f, 0.060f, 0.070f, 4.0f}};
        m_cycle.body(box, 0.008f).addTo(m_body, m_cycle.pod(4, 14, {Finish::TRIM}));
        addRod(
            m_body,
            m_cycle.at(0.0f, 0.690f, -0.200f),
            m_cycle.at(0.0f, 0.700f, 0.060f),
            {0.030f, 0.026f},
            m_cycle.pieces(14, 5),
            {Finish::RUBBER});
        addBothSides(m_body, [&](MeshDraft& side) {
            const Quat turn = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.22f) * Quat::fromAxisAngle(LEFT, -0.16f);
            addRadiator(side, m_cycle, m_cycle.at(0.078f, 0.800f, 0.286f), {0.034f, 0.096f, 0.013f}, turn);
            addRod(
                side,
                m_cycle.at(0.040f, 0.850f, 0.250f),
                m_cycle.at(0.078f, 0.850f, 0.290f),
                {0.007f, 0.007f},
                8,
                {Finish::STEEL});
            addCable(
                side,
                m_cycle.m_detail,
                {m_cycle.at(0.080f, 0.690f, 0.296f),
                 m_cycle.at(0.084f, 0.655f, 0.240f),
                 m_cycle.at(0.050f, 0.650f, 0.150f)},
                0.011f,
                {Finish::RUBBER});
        });
    }

    void addTank() {
        const std::array tank{
            PodCut{{0.0f, 0.900f, -0.060f}, 0.070f, 0.040f, 0.060f, 2.6f},
            PodCut{{0.0f, 0.910f, 0.060f}, 0.096f, 0.062f, 0.075f, 2.6f},
            PodCut{{0.0f, 0.925f, 0.180f}, 0.092f, 0.080f, 0.075f, 2.5f},
            PodCut{{0.0f, 0.930f, 0.275f}, 0.054f, 0.054f, 0.050f, 2.3f}};
        m_cycle.body(tank, 0.012f).addTo(m_body, m_cycle.pod(10, 20, {Finish::TRIM}));
        if (!m_isNear) {
            return;
        }
        const std::array cap{
            LathePoint{0.030f, -0.010f},
            LathePoint{0.030f, 0.016f},
            LathePoint{0.026f, 0.020f},
            LathePoint{0.0f, 0.020f}};
        const Vec3 at = m_cycle.at(0.0f, 1.000f, 0.236f);
        m_body.addLathe(at, normalize(Vec3{0.0f, 1.0f, 0.18f}), cap, m_cycle.pieces(18, 8), {Finish::TRIM});
        addCable(
            m_body,
            m_cycle.m_detail,
            {at + Vec3{0.0f, 0.015f, 0.0f},
             m_cycle.at(0.0f, 1.060f, 0.262f),
             m_cycle.at(0.012f, 1.040f, 0.310f),
             m_cycle.at(0.020f, 0.985f, 0.330f)},
            0.0035f,
            metal(Metal::ALUMINIUM));
    }

    void addSaddle() {
        const std::vector<SkinLine> lines{
            {{{0.0f, 0.988f, -0.665f},
              {0.0f, 0.976f, -0.530f},
              {0.0f, 0.960f, -0.360f},
              {0.0f, 0.953f, -0.200f},
              {0.0f, 0.964f, -0.060f},
              {0.0f, 0.990f, 0.060f},
              {0.0f, 1.022f, 0.155f},
              {0.0f, 1.030f, 0.200f}}},
            {{{0.044f, 0.986f, -0.665f},
              {0.058f, 0.974f, -0.530f},
              {0.066f, 0.957f, -0.360f},
              {0.066f, 0.950f, -0.200f},
              {0.056f, 0.961f, -0.060f},
              {0.045f, 0.986f, 0.060f},
              {0.035f, 1.017f, 0.155f},
              {0.024f, 1.024f, 0.200f}}},
            {{{0.060f, 0.968f, -0.665f},
              {0.080f, 0.950f, -0.530f},
              {0.092f, 0.931f, -0.360f},
              {0.090f, 0.924f, -0.200f},
              {0.076f, 0.933f, -0.060f},
              {0.062f, 0.958f, 0.060f},
              {0.050f, 0.990f, 0.155f},
              {0.036f, 1.004f, 0.200f}}},
            {{{0.066f, 0.932f, -0.665f},
              {0.090f, 0.906f, -0.530f},
              {0.104f, 0.884f, -0.360f},
              {0.102f, 0.874f, -0.200f},
              {0.088f, 0.880f, -0.060f},
              {0.074f, 0.905f, 0.060f},
              {0.060f, 0.950f, 0.155f},
              {0.040f, 0.980f, 0.200f}}}};
        addBothSides(
            m_body, [&](MeshDraft& side) { skinOf(lines, false).addTo(side, m_cycle.skin(26, 4, {Finish::SEAT})); });
        const ShellMesh ends{.m_columns = m_cycle.pieces(6, 2), .m_rows = 1, .m_outside = {Finish::SEAT}};
        addShell(m_body, ends, [&](float across, float down) {
            const float side = 1.0f - 2.0f * across;
            const float top = 0.988f - 0.020f * std::pow(std::abs(side), 3.0f);
            return m_cycle.at(side * std::lerp(0.058f, 0.066f, down), std::lerp(top, 0.930f, down), -0.6645f);
        });
    }

    /// How far out the panels beside the tank are, which have an edge along their middle.
    [[nodiscard]] static float shroudAt(float along, float up) {
        const float base =
            Curve(
                {{-0.10f, 0.096f}, {0.06f, 0.112f}, {0.20f, 0.134f}, {0.32f, 0.158f}, {0.44f, 0.180f}, {0.56f, 0.186f}})
                .softAt(along, 0.03f);
        const float edge = 0.842f + 0.045f * along;
        const float away = up - edge;
        const float ridge = std::hypot(away, SOFT_EDGE);
        const float leaning = std::max(up - 0.890f, 0.0f);
        return base + 0.014f + 0.02f * away - 0.18f * ridge - 5.0f * leaning * leaning;
    }

    /// The panels beside the tank that lead air into the radiators behind them.
    void addShrouds() {
        const Outline shroud{
            {-0.072f, 0.876f, 0.02f},
            {0.060f, 0.908f, 0.05f},
            {0.150f, 0.955f, 0.05f},
            {0.205f, 1.000f, 0.02f},
            {0.300f, 0.988f, 0.04f},
            {0.410f, 0.945f, 0.05f},
            {0.540f, 0.900f, 0.02f},
            {0.548f, 0.872f, 0.02f},
            {0.508f, 0.770f, 0.05f},
            {0.462f, 0.650f, 0.03f},
            {0.438f, 0.622f, 0.02f},
            {0.352f, 0.652f, 0.02f},
            {0.318f, 0.706f, 0.03f},
            {0.200f, 0.730f, 0.04f},
            {0.060f, 0.742f, 0.05f},
            {-0.050f, 0.794f, 0.03f}};
        std::vector<Outline> vents;
        if (m_isNear) {
            vents.push_back(
                {{0.388f, 0.838f, 0.01f}, {0.480f, 0.836f, 0.012f}, {0.440f, 0.742f, 0.02f}, {0.404f, 0.752f, 0.012f}});
        }
        const Outline dart{
            {-0.030f, 0.862f, 0.004f},
            {0.120f, 0.884f, 0.004f},
            {0.372f, 0.874f, 0.004f},
            {0.352f, 0.835f, 0.004f},
            {0.180f, 0.815f, 0.004f},
            {0.262f, 0.768f, 0.004f},
            {0.160f, 0.760f, 0.004f},
            {0.060f, 0.808f, 0.004f}};
        CutoutMesh paint = m_cycle.cutout({Finish::PAINT}, 0.004f, 0.002f);
        paint.m_cell *= m_cycle.m_detail.m_hasTrifles ? 0.5f : 0.9f;
        addBothSides(m_body, [&](MeshDraft& side) {
            addPanel(side, m_cycle, shroud, vents, paint, shroudAt);
            if (!m_isNear) {
                return;
            }
            CutoutMesh mark = m_cycle.cutout({Finish::CARGO}, 0.0f, 0.0f);
            mark.m_hasBack = false;
            mark.m_cell = paint.m_cell;
            addPanel(
                side, m_cycle, dart, {}, mark, [](float along, float up) { return shroudAt(along, up) + 0.0018f; });
            for (const std::array<float, 2>& at :
                 {std::array{0.292f, 0.952f}, std::array{0.425f, 0.655f}, std::array{0.010f, 0.785f}}) {
                const Vec3 bolt = m_cycle.at(shroudAt(at[0], at[1]), at[1], at[0]);
                addBolt(side, m_cycle.m_detail, bolt, LEFT, 0.0075f, metal(Metal::BLACK));
                addRod(
                    side,
                    bolt,
                    m_cycle.at(0.066f, at[1], std::min(at[0], 0.310f)),
                    {0.006f, 0.006f},
                    6,
                    {Finish::TRIM});
            }
        });
    }

    [[nodiscard]] static float plateAt(float along, float up) {
        const float base =
            Curve({{-0.76f, 0.104f}, {-0.60f, 0.122f}, {-0.40f, 0.130f}, {-0.17f, 0.119f}}).softAt(along, 0.03f);
        return base + 0.010f - 0.20f * std::hypot(up - 0.80f, SOFT_EDGE);
    }

    /// The panels below the saddle and the plates for numbers behind them.
    void addSides() {
        const Outline panel{
            {-0.040f, 0.888f, 0.01f},
            {-0.200f, 0.884f, 0.05f},
            {-0.360f, 0.894f, 0.05f},
            {-0.530f, 0.916f, 0.05f},
            {-0.690f, 0.948f, 0.01f},
            {-0.690f, 0.920f, 0.01f},
            {-0.520f, 0.875f, 0.05f},
            {-0.330f, 0.825f, 0.05f},
            {-0.170f, 0.780f, 0.02f},
            {-0.110f, 0.752f, 0.02f},
            {-0.040f, 0.782f, 0.01f}};
        const Outline plate{
            {-0.158f, 0.806f, 0.015f},
            {-0.330f, 0.852f, 0.05f},
            {-0.540f, 0.908f, 0.05f},
            {-0.640f, 0.926f, 0.03f},
            {-0.752f, 0.918f, 0.02f},
            {-0.748f, 0.862f, 0.03f},
            {-0.650f, 0.752f, 0.05f},
            {-0.520f, 0.652f, 0.05f},
            {-0.402f, 0.606f, 0.02f},
            {-0.372f, 0.684f, 0.04f},
            {-0.280f, 0.752f, 0.05f}};
        const Outline cover{
            {-0.150f, 0.790f, 0.02f},
            {-0.290f, 0.770f, 0.03f},
            {-0.392f, 0.700f, 0.03f},
            {-0.402f, 0.590f, 0.02f},
            {-0.250f, 0.572f, 0.03f},
            {-0.180f, 0.660f, 0.03f}};
        addBothSides(m_body, [&](MeshDraft& side) {
            addPanel(
                side, m_cycle, panel, {}, m_cycle.cutout({Finish::PAINT}, 0.004f, 0.002f), [](float along, float up) {
                    return Curve({{-0.70f, 0.082f}, {-0.50f, 0.103f}, {-0.30f, 0.113f}, {-0.04f, 0.101f}}).at(along) +
                           0.10f * (0.86f - up);
                });
            addPanel(side, m_cycle, plate, {}, m_cycle.cutout({Finish::CARGO}, 0.004f, 0.0022f), plateAt);
            if (m_isFar) {
                return;
            }
            addPanel(side, m_cycle, cover, {}, m_cycle.cutout({Finish::TRIM}, 0.004f, 0.002f), [](float along, float) {
                return 0.100f + 0.02f * (-0.15f - along);
            });
            if (!m_isNear) {
                return;
            }
            for (const std::array<float, 2>& at :
                 {std::array{-0.410f, 0.650f}, std::array{-0.620f, 0.872f}, std::array{-0.300f, 0.815f}}) {
                const Vec3 bolt = m_cycle.at(plateAt(at[0], at[1]), at[1], at[0]);
                addBolt(side, m_cycle.m_detail, bolt, LEFT, 0.0070f, metal(Metal::BLACK));
                addRod(side, bolt, bolt - LEFT * 0.045f, {0.007f, 0.007f}, 6, {Finish::TRIM});
            }
        });
    }

    /// The mudguard above the rear wheel, with the lamp below its tip.
    void addTail() {
        const std::vector<SkinLine> lines{
            {{{0.0f, 1.026f, -1.070f},
              {0.0f, 1.020f, -0.940f},
              {0.0f, 1.002f, -0.800f},
              {0.0f, 0.974f, -0.660f},
              {0.0f, 0.940f, -0.560f}}},
            {{{0.020f, 1.024f, -1.064f},
              {0.034f, 1.019f, -0.940f},
              {0.040f, 1.003f, -0.800f},
              {0.040f, 0.977f, -0.660f},
              {0.034f, 0.944f, -0.560f}},
             true},
            {{{0.040f, 1.016f, -1.050f},
              {0.073f, 1.006f, -0.940f},
              {0.086f, 0.990f, -0.800f},
              {0.086f, 0.964f, -0.660f},
              {0.076f, 0.932f, -0.560f}},
             true},
            {{{0.040f, 1.006f, -1.050f},
              {0.076f, 0.982f, -0.940f},
              {0.091f, 0.954f, -0.800f},
              {0.094f, 0.918f, -0.660f},
              {0.084f, 0.888f, -0.560f}}}};
        addBothSides(m_body, [&](MeshDraft& side) {
            skinOf(lines, false).addTo(side, m_cycle.skin(14, 2, {Finish::PAINT}, 0.0035f));
        });
        if (m_isFar) {
            return;
        }
        const Vec3 lamp = m_plan.m_tailLamp;
        addLampPod(
            m_body,
            lamp,
            Quat::fromAxisAngle(LEFT, 0.18f),
            {0.038f, 0.017f, 0.050f},
            m_cycle,
            tailLampOf(m_cycle),
            {Finish::TRIM});
        m_body.addBox(
            lamp + Vec3{0.0f, 0.017f, 0.050f}, {0.028f, 0.0155f, 0.040f}, 0.006f, m_cycle.pieces(2, 0), {Finish::TRIM});
        const std::array flap{
            PodCut{{0.0f, 0.915f, -0.565f}, 0.070f, 0.010f, 0.030f, 3.0f},
            PodCut{{0.0f, 0.780f, -0.460f}, 0.064f, 0.010f, 0.012f, 3.0f},
            PodCut{{0.0f, 0.640f, -0.405f}, 0.056f, 0.007f, 0.007f, 3.0f},
            PodCut{{0.0f, 0.540f, -0.385f}, 0.050f, 0.006f, 0.006f, 3.0f}};
        m_cycle.body(flap, 0.003f).addTo(m_body, m_cycle.pod(8, 12, {Finish::TRIM}));
    }

    void addFront() {
        MeshDraft& steered = m_cycle[Part::STEERING_WHEEL];
        const Vec3 axle = m_cycle.m_frame.wheelMiddle(0, true);
        const Vec3& axis = m_cycle.m_frame.m_cycle.m_headAxis;
        const ForkPlan fork{
            .m_across = 0.104f,
            .m_ahead = 0.030f,
            .m_upperRadius = 0.028f,
            .m_lowerRadius = 0.0235f,
            .m_upperEnd = -0.40f,
            .m_upper = metal(Metal::ALUMINIUM),
            .m_lower = {Finish::BRIGHT}};
        addFork(m_cycle, fork);
        addCaliper(
            m_cycle.m_frontHub,
            axle,
            {.m_across = discPlace(m_cycle.m_frame),
             .m_radius = DISC_RADIUS,
             .m_angle = -1.10f,
             .m_mount = Vec3{fork.m_across, axle.y, axle.z} + axis * 0.080f},
            m_cycle);
        addBothSides(m_cycle.m_frontHub, [&](MeshDraft& side) {
            const Vec3 ahead{0.0f, -axis.z, axis.y};
            const Vec3 foot = Vec3{fork.m_across, axle.y, axle.z};
            const Vec3 top = m_cycle.onHead(fork.m_across, fork.m_upperEnd - 0.030f, fork.m_ahead);
            const std::size_t rows = m_cycle.pieces(8, 2);
            const ShellMesh guard{
                .m_columns = m_cycle.pieces(10, 3),
                .m_rows = rows,
                .m_thickness = 0.003f,
                .m_outside = {Finish::CARGO}};
            addShell(side, guard, [&](float across, float down) {
                const float turn = std::lerp(-2.0f, 2.0f, across);
                const float wide = std::lerp(0.034f, 0.029f, down);
                const Vec3 middle = lerp(top, foot + axis * 0.012f, down);
                return middle + LEFT * (-wide * std::sin(turn)) + ahead * (wide * std::cos(turn));
            });
            for (const float share : {0.30f, 0.75f}) {
                const Vec3 at = lerp(top, foot, share);
                addRod(side, at, at + ahead * std::lerp(0.033f, 0.028f, share), {0.008f, 0.008f}, 6, {Finish::TRIM});
            }
        });
        const std::vector<SkinLine> lines{
            {{{0.0f, 0.836f, 0.330f},
              {0.0f, 0.868f, 0.450f},
              {0.0f, 0.882f, 0.590f},
              {0.0f, 0.876f, 0.740f},
              {0.0f, 0.850f, 0.890f},
              {0.0f, 0.800f, 1.040f}}},
            {{{0.022f, 0.836f, 0.330f},
              {0.032f, 0.867f, 0.450f},
              {0.036f, 0.880f, 0.590f},
              {0.036f, 0.873f, 0.740f},
              {0.030f, 0.847f, 0.888f},
              {0.016f, 0.800f, 1.034f}},
             true},
            {{{0.050f, 0.824f, 0.330f},
              {0.070f, 0.854f, 0.450f},
              {0.080f, 0.866f, 0.590f},
              {0.079f, 0.858f, 0.740f},
              {0.066f, 0.834f, 0.880f},
              {0.034f, 0.798f, 1.010f}},
             true},
            {{{0.054f, 0.806f, 0.330f},
              {0.076f, 0.830f, 0.450f},
              {0.086f, 0.838f, 0.590f},
              {0.084f, 0.830f, 0.740f},
              {0.069f, 0.812f, 0.876f},
              {0.034f, 0.788f, 1.006f}}}};
        addBothSides(steered, [&](MeshDraft& side) {
            skinOf(lines, true).addTo(side, m_cycle.skin(16, 2, {Finish::PAINT}, 0.0035f));
            if (m_isNear) {
                const Vec3 bolt = m_cycle.m_space.onHead({0.026f, 0.868f, 0.450f});
                addRod(side, bolt, bolt + axis * 0.045f, {0.009f, 0.009f}, 8, metal(Metal::BLACK));
            }
        });
    }

    /// The shield in front of the handlebars, which carries the head lamp.
    void addMask() {
        MeshDraft& steered = m_cycle[Part::STEERING_WHEEL];
        const auto place = [&](const Vec2& at, float proud) {
            const float along = 0.492f - 0.42f * (at.y - 0.95f) - 3.2f * at.x * at.x + proud;
            return m_cycle.m_space.onHead({-at.x, at.y, along});
        };
        const auto shaped = [&](MeshDraft& draft,
                                const Outline& outline,
                                std::span<const Outline> holes,
                                const CutoutMesh& mesh,
                                float proud) {
            addCutout(draft, outline, holes, mesh, [&](const Vec2& at) { return place(at, proud); });
        };
        const Outline shield{
            {-0.030f, 1.192f, 0.02f},
            {-0.082f, 1.176f, 0.03f},
            {-0.124f, 1.090f, 0.04f},
            {-0.128f, 1.010f, 0.04f},
            {-0.100f, 0.925f, 0.03f},
            {-0.052f, 0.892f, 0.03f},
            {0.052f, 0.892f, 0.03f},
            {0.100f, 0.925f, 0.03f},
            {0.128f, 1.010f, 0.04f},
            {0.124f, 1.090f, 0.04f},
            {0.082f, 1.176f, 0.03f},
            {0.030f, 1.192f, 0.02f}};
        const bool isWide = m_cycle.m_recipe.m_headLamps >= HeadLamps::SQUARE;
        const Outline oblong{
            {-0.076f, 1.020f, 0.020f}, {-0.066f, 0.938f, 0.020f}, {0.066f, 0.938f, 0.020f}, {0.076f, 1.020f, 0.020f}};
        const Outline lamp = isWide ? oblong : ringOf(0.0f, 0.982f, 0.056f, 14);
        std::vector<Outline> holes;
        if (m_isNear) {
            holes.push_back(lamp);
        }
        CutoutMesh paint = m_cycle.cutout({Finish::PAINT}, 0.004f, 0.0024f);
        paint.m_cell = std::min(paint.m_cell, 0.032f * (m_isNear ? 1.0f : 8.0f));
        shaped(steered, shield, holes, paint, 0.0f);
        CutoutMesh glass = m_cycle.cutout(headLampOf(m_cycle), 0.0f, 0.0f);
        glass.m_isLamp = true;
        glass.m_hasBack = false;
        glass.m_cell = std::min(glass.m_cell, 0.05f);
        shaped(steered, lamp, {}, glass, m_isNear ? -0.0035f : 0.002f);
        if (m_isNear) {
            const Outline number{
                {-0.068f, 1.158f, 0.015f},
                {-0.100f, 1.088f, 0.02f},
                {-0.090f, 1.042f, 0.015f},
                {0.090f, 1.042f, 0.015f},
                {0.100f, 1.088f, 0.02f},
                {0.068f, 1.158f, 0.015f}};
            CutoutMesh mark = m_cycle.cutout({Finish::CARGO}, 0.0f, 0.0f);
            mark.m_hasBack = false;
            mark.m_cell = paint.m_cell;
            shaped(steered, number, {}, mark, 0.0022f);
            const Vec3 bowl = place({0.0f, 0.980f}, -0.034f);
            steered.addBox(
                bowl,
                {isWide ? 0.066f : 0.050f, 0.042f, 0.022f},
                0.010f,
                m_cycle.pieces(2, 1),
                {Finish::TRIM},
                Quat::fromAxisAngle(LEFT, -0.40f));
        }
        if (!m_isFar) {
            addBothSides(steered, [&](MeshDraft& side) {
                for (const float up : {0.945f, 1.060f}) {
                    const Vec3 end = place({-0.094f, up}, -0.004f);
                    const float height = (up - m_cycle.m_space.onHead({0.0f, 1.03f, 0.332f}).y);
                    const Vec3 leg = m_cycle.onHead(0.104f, 1.05f * height, 0.030f);
                    addRod(side, leg, end, {0.008f, 0.008f}, m_cycle.pieces(8, 3), {Finish::RUBBER});
                }
            });
        }
        if (m_cycle.m_recipe.m_windshield == Windshield::NONE) {
            return;
        }
        const float top = m_cycle.m_recipe.m_windshield == Windshield::TALL ? 1.400f : 1.270f;
        const Outline screen{
            {-0.030f, top, 0.03f},
            {-0.086f, top - 0.030f, 0.04f},
            {-0.118f, 1.120f, 0.04f},
            {-0.100f, 1.085f, 0.02f},
            {0.100f, 1.085f, 0.02f},
            {0.118f, 1.120f, 0.04f},
            {0.086f, top - 0.030f, 0.04f},
            {0.030f, top, 0.03f}};
        CutoutMesh clear = m_cycle.cutout({Finish::GLASS}, 0.003f, 0.0f);
        clear.m_inside = {Finish::GLASS};
        shaped(m_cycle.m_parts[Part::STEERING_WHEEL].m_glass, screen, {}, clear, 0.0040f);
        for (const float across : {-0.080f, 0.080f}) {
            addBolt(
                steered,
                m_cycle.m_detail,
                place({across, 1.100f}, 0.005f),
                normalize(Vec3{0.0f, 0.42f, 1.0f}),
                0.006f,
                {Finish::TRIM});
        }
    }

    /// The shells in front of the grips, each on a bow from the end of the bar to its middle.
    void addHandGuards() {
        if (m_isFar) {
            return;
        }
        const Vec3& grip = m_cycle.m_frame.m_cycle.m_grip;
        const Vec3 way = gripDirection(m_cycle.m_recipe.m_handlebars);
        addBothSides(m_cycle[Part::STEERING_WHEEL], [&](MeshDraft& side) {
            const std::array bow{
                grip + way * 0.055f,
                grip + Vec3{0.072f, 0.002f, 0.038f},
                grip + Vec3{0.028f, 0.004f, 0.100f},
                grip + Vec3{-0.070f, 0.000f, 0.116f},
                grip + Vec3{-0.128f, -0.004f, 0.072f},
                grip - way * 0.140f};
            const auto path = smoothLine(bow, m_cycle.pieces(4, 1));
            side.addTube(path, 0.0065f, m_cycle.pieces(10, 3), metal(Metal::ALUMINIUM));
            const ShellMesh shell{
                .m_columns = m_cycle.pieces(14, 3),
                .m_rows = m_cycle.pieces(6, 2),
                .m_thickness = 0.003f,
                .m_outside = {Finish::TRIM}};
            addShell(side, shell, [&](float across, float down) {
                const float where = std::lerp(0.78f, 0.24f, across) * static_cast<float>(path.size() - 1);
                const auto index = std::min(static_cast<std::size_t>(where), path.size() - 2);
                const Vec3 middle = lerp(path[index], path[index + 1], where - static_cast<float>(index));
                const float high =
                    0.046f * std::sqrt(std::max(1.0f - std::pow(std::abs(2.0f * across - 1.0f), 4.0f), 0.08f));
                const float up = 1.0f - 2.0f * down;
                return middle + Vec3{0.0f, up * high + 0.004f, 0.006f - 0.020f * up * up};
            });
        });
    }

    CycleDraft& m_cycle;
    const CyclePlan& m_plan;
    MeshDraft& m_body;
    bool m_isNear = true;
    bool m_isFar = false;
};

}  // namespace

void addDirtBike(CycleDraft& cycle, const CyclePlan& plan) {
    DirtBike(cycle, plan).build();
}

}  // namespace MakersDozen::Vehicles
