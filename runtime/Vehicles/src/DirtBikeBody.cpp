#include <array>
#include <cmath>
#include <numbers>

#include "CycleBodies.h"
#include "CycleChassis.h"
#include "CycleWheels.h"
#include "Moulding.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float DISC_RADIUS = 0.130f;
constexpr float REAR_DISC_RADIUS = 0.120f;
constexpr float TUBE_RADIUS = 0.0165f;

/// Puts the bodywork of a motorcycle for soft ground on its frame.
class DirtBike final {
public:
    DirtBike(CycleDraft& cycle, const CyclePlan& plan) : m_cycle(cycle), m_plan(plan), m_body(cycle[Part::BODY]) {
    }

    void build() {
        addFrame();
        addMotor(
            m_cycle,
            {.m_middle = {0.0f, 0.475f, -0.02f},
             .m_half = {0.105f, 0.115f, 0.170f},
             .m_head = {0.0f, 0.805f, 0.115f},
             .m_halfWide = 0.072f,
             .m_halfDeep = 0.076f,
             .m_fins = 0});
        addTankAndSeat();
        addShrouds();
        addRear();
        addPegs(m_cycle, 0.110f);
        addExhausts(
            m_body,
            m_cycle,
            m_plan,
            0.92f,
            {{-0.02f, 0.735f, 0.18f}, {-0.05f, 0.690f, 0.285f}, {-0.105f, 0.590f, 0.250f}, {-0.125f, 0.610f, 0.05f}});
        addFront();
        addSwingarm(m_cycle, REAR_DISC_RADIUS, {Finish::STEEL});
        addHandlebars(m_cycle, m_cycle.onHead(0.0f, 0.060f, 0.0f));
        addMirrors(m_cycle, m_plan, {Finish::TRIM});
        addPlateHolder(m_cycle, m_plan.m_plateFoot, m_plan.m_plate);
        addLuggage(m_cycle, m_cycle.at(0.0f, 0.97f, -0.52f), m_cycle.at(0.0f, 1.00f, -0.88f), 0.085f);
    }

private:
    [[nodiscard]] std::vector<Vec3> line(std::initializer_list<Vec3> knots) const {
        std::vector<Vec3> moved;
        for (const Vec3& knot : knots) {
            moved.push_back(m_cycle.at(knot.x, knot.y, knot.z));
        }
        return smoothLine(moved, m_cycle.pieces(4, 1));
    }

    void addFrame() {
        const std::size_t sides = m_cycle.pieces(10, 3);
        const Dress steel{Finish::TRIM};
        addRod(
            m_body,
            m_cycle.onHead(0.0f, -0.015f, 0.0f),
            m_cycle.onHead(0.0f, -0.160f, 0.0f),
            {0.033f, 0.033f},
            sides,
            steel);
        m_body.addTube(
            line({{0.0f, 0.900f, 0.385f}, {0.0f, 0.780f, 0.330f}, {0.0f, 0.600f, 0.225f}}), 0.021f, sides, steel);
        addBothSides(m_body, [&](MeshDraft& side) {
            const std::array spar{
                PodCut{{0.082f, 0.395f, -0.200f}, 0.012f, 0.026f, 0.026f, 3.4f},
                PodCut{{0.086f, 0.560f, -0.205f}, 0.013f, 0.024f, 0.024f, 3.4f},
                PodCut{{0.080f, 0.740f, -0.120f}, 0.013f, 0.026f, 0.024f, 3.4f},
                PodCut{{0.066f, 0.850f, 0.080f}, 0.012f, 0.026f, 0.026f, 3.4f},
                PodCut{{0.026f, 0.950f, 0.330f}, 0.012f, 0.032f, 0.032f, 3.4f}};
            m_cycle.body(spar, 0.004f).addTo(side, m_cycle.pod(12, 12, {Finish::STEEL}, 0.9f));
            if (!m_cycle.m_detail.m_hasRods) {
                return;
            }
            side.addTube(
                line(
                    {{0.0f, 0.600f, 0.225f},
                     {0.055f, 0.450f, 0.205f},
                     {0.070f, 0.362f, 0.105f},
                     {0.075f, 0.355f, -0.080f},
                     {0.085f, 0.400f, -0.205f}}),
                TUBE_RADIUS,
                sides,
                steel);
            side.addTube(
                line({{0.080f, 0.840f, -0.050f}, {0.072f, 0.900f, -0.300f}, {0.062f, 0.935f, -0.600f}}),
                0.0125f,
                sides,
                steel);
            side.addTube(
                line({{0.090f, 0.600f, -0.200f}, {0.080f, 0.740f, -0.330f}, {0.066f, 0.915f, -0.500f}}),
                0.0115f,
                sides,
                steel);
        });
        const std::array guard{
            PodCut{{0.0f, 0.338f, -0.130f}, 0.075f, 0.012f, 0.010f, 3.0f},
            PodCut{{0.0f, 0.334f, 0.080f}, 0.090f, 0.014f, 0.012f, 3.0f},
            PodCut{{0.0f, 0.390f, 0.215f}, 0.080f, 0.012f, 0.012f, 3.0f},
            PodCut{{0.0f, 0.500f, 0.262f}, 0.055f, 0.010f, 0.010f, 3.0f}};
        m_cycle.body(guard, 0.004f).addTo(m_body, m_cycle.pod(10, 14, {Finish::TRIM}));
        if (!m_cycle.m_detail.m_isFar) {
            addDamper(m_body, m_cycle.at(0.0f, 0.830f, -0.150f), m_cycle.at(0.0f, 0.430f, -0.275f), m_cycle);
        }
    }

    void addTankAndSeat() {
        const std::array tank{
            PodCut{{0.0f, 0.870f, -0.050f}, 0.080f, 0.050f, 0.090f, 2.6f},
            PodCut{{0.0f, 0.890f, 0.070f}, 0.105f, 0.070f, 0.100f, 2.6f},
            PodCut{{0.0f, 0.910f, 0.190f}, 0.100f, 0.085f, 0.090f, 2.5f},
            PodCut{{0.0f, 0.925f, 0.285f}, 0.060f, 0.060f, 0.060f, 2.3f}};
        m_cycle.body(tank, 0.012f).addTo(m_body, m_cycle.pod(12, 22, {Finish::PAINT}));
        const std::array saddle{
            PodCut{{0.0f, 0.950f, -0.640f}, 0.068f, 0.026f, 0.040f, 3.0f},
            PodCut{{0.0f, 0.928f, -0.440f}, 0.086f, 0.028f, 0.050f, 3.0f},
            PodCut{{0.0f, 0.922f, -0.240f}, 0.078f, 0.030f, 0.050f, 3.0f},
            PodCut{{0.0f, 0.936f, -0.040f}, 0.062f, 0.030f, 0.045f, 2.8f},
            PodCut{{0.0f, 0.968f, 0.120f}, 0.054f, 0.028f, 0.040f, 2.6f},
            PodCut{{0.0f, 0.990f, 0.185f}, 0.040f, 0.018f, 0.030f, 2.4f}};
        m_cycle.body(saddle, 0.010f).addTo(m_body, m_cycle.pod(16, 20, {Finish::SEAT}));
        if (m_cycle.m_detail.m_hasMarks) {
            const Vec3 cap = m_cycle.at(0.0f, 0.992f, 0.225f);
            addRod(
                m_body, cap, cap + Vec3{0.0f, 0.020f, 0.004f}, {0.028f, 0.026f}, m_cycle.pieces(14, 6), {Finish::TRIM});
        }
    }

    /// The wings beside the tank that lead air into the coolers behind them.
    void addShrouds() {
        addBothSides(m_body, [&](MeshDraft& side) {
            const ShellMesh mesh{
                .m_columns = m_cycle.pieces(14, 4),
                .m_rows = m_cycle.pieces(10, 3),
                .m_thickness = 0.004f,
                .m_outside = {Finish::PAINT}};
            const Curve top({{0.0f, 0.905f}, {0.45f, 0.925f}, {1.0f, 0.915f}});
            const Curve foot({{0.0f, 0.850f}, {0.45f, 0.735f}, {0.80f, 0.640f}, {1.0f, 0.715f}});
            addShell(side, mesh, [&](float across, float down) {
                const float along = std::lerp(-0.190f, 0.420f - 0.10f * down * down, across);
                const float out = std::lerp(0.108f, 0.182f, std::pow(across, 1.4f)) - 0.034f * down * down;
                const float crease = 0.012f * std::exp(-std::pow((down - 0.35f) / 0.14f, 2.0f)) * across;
                return m_cycle.at(out + crease, std::lerp(top.at(across), foot.at(across), down), along);
            });
            const Quat turn = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.20f);
            side.addBox(
                m_cycle.at(0.094f, 0.765f, 0.270f), {0.050f, 0.105f, 0.013f}, 0.004f, 1, {Finish::TRIM}, turn, 0.6f);
            if (m_cycle.m_detail.m_hasTrifles) {
                for (const float up : evenly(-0.09f, 0.09f, 6)) {
                    side.addBox(
                        m_cycle.at(0.092f, 0.760f + up, 0.288f),
                        {0.044f, 0.004f, 0.008f},
                        0.0f,
                        0,
                        {Finish::TRIM},
                        turn);
                }
            }
        });
    }

    /// The panels below the saddle and the rear mudguard.
    void addRear() {
        addBothSides(m_body, [&](MeshDraft& side) {
            const ShellMesh mesh{
                .m_columns = m_cycle.pieces(12, 3),
                .m_rows = m_cycle.pieces(8, 3),
                .m_thickness = 0.004f,
                .m_outside = {Finish::PAINT}};
            const Curve top({{0.0f, 0.925f}, {0.5f, 0.895f}, {1.0f, 0.885f}});
            const Curve foot({{0.0f, 0.890f}, {0.35f, 0.775f}, {0.75f, 0.690f}, {1.0f, 0.770f}});
            addShell(side, mesh, [&](float across, float down) {
                const float out =
                    0.098f + 0.020f * std::sin(std::numbers::pi_v<float> * std::min(across, 0.8f)) - 0.018f * down;
                return m_cycle.at(
                    out, std::lerp(top.at(across), foot.at(across), down), std::lerp(-0.660f, -0.130f, across));
            });
        });
        const std::array guard{
            PodCut{{0.0f, 1.012f, -1.050f}, 0.045f, 0.006f, 0.010f, 3.0f},
            PodCut{{0.0f, 1.006f, -0.920f}, 0.074f, 0.010f, 0.018f, 3.0f},
            PodCut{{0.0f, 0.972f, -0.720f}, 0.084f, 0.012f, 0.026f, 3.0f},
            PodCut{{0.0f, 0.918f, -0.560f}, 0.080f, 0.012f, 0.026f, 3.0f},
            PodCut{{0.0f, 0.830f, -0.440f}, 0.066f, 0.010f, 0.020f, 3.0f}};
        const Pod pod = m_cycle.body(guard, 0.005f);
        pod.addTo(m_body, m_cycle.pod(14, 18, {Finish::PAINT}));
        addLampPod(
            m_body,
            m_plan.m_tailLamp + Vec3{0.0f, -0.030f, -0.030f},
            Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.25f),
            {0.036f, 0.018f, 0.050f},
            m_cycle,
            tailLampOf(m_cycle),
            {Finish::TRIM});
    }

    void addFront() {
        MeshDraft& steered = m_cycle[Part::STEERING_WHEEL];
        const Vec3 axle = m_cycle.m_frame.wheelMiddle(0, true);
        const ForkPlan fork{
            .m_across = 0.104f,
            .m_ahead = 0.030f,
            .m_upperRadius = 0.028f,
            .m_lowerRadius = 0.0235f,
            .m_upperEnd = -0.40f};
        addFork(m_cycle, fork);
        addCaliper(m_cycle.m_frontHub, axle, discPlace(m_cycle.m_frame), DISC_RADIUS, -1.35f, m_cycle);
        addBothSides(m_cycle.m_frontHub, [&](MeshDraft& side) {
            const Vec3& axis = m_cycle.m_frame.m_cycle.m_headAxis;
            const Vec3 ahead{0.0f, -axis.z, axis.y};
            const Vec3 foot = Vec3{fork.m_across, axle.y, axle.z} + ahead * 0.004f;
            const Vec3 top = m_cycle.onHead(fork.m_across, fork.m_upperEnd - 0.02f, fork.m_ahead + 0.034f);
            const std::array guard{
                PodCut{foot + ahead * 0.022f, 0.030f, 0.010f, 0.010f, 3.0f},
                PodCut{lerp(foot + ahead * 0.034f, top, 0.45f), 0.030f, 0.010f, 0.010f, 3.0f},
                PodCut{top, 0.024f, 0.008f, 0.008f, 3.0f}};
            Pod(guard, 0.004f).addTo(side, m_cycle.pod(6, 12, {Finish::PAINT}));
        });
        const std::array mudguard{
            PodCut{{0.0f, 0.780f, 0.390f}, 0.045f, 0.007f, 0.010f, 3.0f},
            PodCut{{0.0f, 0.836f, 0.520f}, 0.068f, 0.012f, 0.022f, 3.0f},
            PodCut{{0.0f, 0.862f, 0.700f}, 0.078f, 0.014f, 0.030f, 3.0f},
            PodCut{{0.0f, 0.848f, 0.880f}, 0.072f, 0.012f, 0.026f, 3.0f},
            PodCut{{0.0f, 0.806f, 1.030f}, 0.050f, 0.007f, 0.014f, 3.0f},
            PodCut{{0.0f, 0.780f, 1.085f}, 0.028f, 0.004f, 0.006f, 2.6f}};
        m_cycle.head(mudguard, 0.004f).addTo(steered, m_cycle.pod(16, 18, {Finish::PAINT}));
        addMask(steered);
    }

    /// What carries the head lamp in front of the handlebars.
    void addMask(MeshDraft& steered) {
        const std::array mask{
            PodCut{{0.0f, 0.900f, 0.480f}, 0.070f, 0.030f, 0.032f, 3.2f},
            PodCut{{0.0f, 0.960f, 0.475f}, 0.098f, 0.034f, 0.040f, 3.2f},
            PodCut{{0.0f, 1.060f, 0.445f}, 0.104f, 0.030f, 0.036f, 3.0f},
            PodCut{{0.0f, 1.145f, 0.405f}, 0.078f, 0.018f, 0.020f, 2.8f},
            PodCut{{0.0f, 1.185f, 0.385f}, 0.046f, 0.008f, 0.010f, 2.6f}};
        const Pod pod = m_cycle.head(mask, 0.008f);
        pod.addTo(steered, m_cycle.pod(12, 24, {Finish::PAINT}));
        const std::size_t segments = m_cycle.pieces(28, 8);
        pod.addPatch(
            steered,
            {.m_around = 0.75f, .m_along = 0.36f, .m_halfAround = 0.150f, .m_halfAlong = 0.205f, .m_squareness = 3.0f},
            segments,
            0.002f,
            {Finish::TRIM});
        const Vec3 lamp = m_plan.m_headLamp;
        const bool isWide = m_cycle.m_recipe.m_headLamps >= HeadLamps::SQUARE;
        addLampPod(
            steered,
            lamp - Vec3{0.0f, 0.0f, 0.012f},
            Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.12f) * lookingAhead(),
            isWide ? Vec3{0.070f, 0.046f, 0.040f} : Vec3{0.054f, 0.054f, 0.040f},
            m_cycle,
            headLampOf(m_cycle),
            {Finish::TRIM});
        if (m_cycle.m_recipe.m_windshield != Windshield::NONE) {
            const float rise = m_cycle.m_recipe.m_windshield == Windshield::TALL ? 0.22f : 0.10f;
            const ShellMesh mesh{
                .m_columns = m_cycle.pieces(12, 4),
                .m_rows = m_cycle.pieces(8, 3),
                .m_outside = {Finish::GLASS},
                .m_inside = {Finish::GLASS}};
            addShell(m_cycle.m_parts[Part::STEERING_WHEEL].m_glass, mesh, [&](float across, float down) {
                const float side = 1.0f - 2.0f * across;
                const float height = std::lerp(1.150f + rise, 1.060f, down) - 0.035f * side * side * (1.0f - down);
                const float along = std::lerp(0.330f, 0.492f, down) - 0.075f * side * side;
                return m_cycle.m_space.onHead({side * std::lerp(0.105f, 0.112f, down), height, along});
            });
        }
    }

    CycleDraft& m_cycle;
    const CyclePlan& m_plan;
    MeshDraft& m_body;
};

}  // namespace

void addDirtBike(CycleDraft& cycle, const CyclePlan& plan) {
    DirtBike(cycle, plan).build();
}

}  // namespace MakersDozen::Vehicles
