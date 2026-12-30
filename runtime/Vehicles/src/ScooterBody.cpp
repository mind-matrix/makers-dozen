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

constexpr float DISC_RADIUS = 0.105f;

/// Puts the bodywork of a scooter around its frame.
class Scooter final {
public:
    Scooter(CycleDraft& cycle, const CyclePlan& plan) :
            m_cycle(cycle), m_plan(plan), m_body(cycle[Part::BODY]), m_segments(cycle.pieces(28, 8)) {
    }

    void build() {
        addApron();
        addFloor();
        addBack();
        addSaddle();
        addCowl();
        addFront();
        addEngine();
        addHandlebars(m_cycle, m_cycle.onHead(0.0f, 0.075f, 0.010f));
        addMirrors(m_cycle, m_plan, {Finish::PAINT});
        addPlateHolder(m_cycle, m_plan.m_plateFoot, m_plan.m_plate);
        addLuggage(m_cycle, m_cycle.at(0.0f, 0.775f, -0.70f), m_cycle.at(0.0f, 0.750f, -1.02f), 0.105f);
    }

private:
    /// The shield in front of the legs.
    void addApron() {
        const std::array apron{
            PodCut{{0.0f, 0.230f, 0.265f}, 0.090f, 0.030f, 0.040f, 2.8f},
            PodCut{{0.0f, 0.330f, 0.290f}, 0.140f, 0.040f, 0.070f, 2.8f},
            PodCut{{0.0f, 0.480f, 0.315f}, 0.190f, 0.045f, 0.125f, 2.6f},
            PodCut{{0.0f, 0.620f, 0.330f}, 0.218f, 0.048f, 0.205f, 2.4f},
            PodCut{{0.0f, 0.740f, 0.325f}, 0.212f, 0.048f, 0.215f, 2.3f},
            PodCut{{0.0f, 0.850f, 0.305f}, 0.170f, 0.046f, 0.150f, 2.3f},
            PodCut{{0.0f, 0.925f, 0.285f}, 0.105f, 0.042f, 0.080f, 2.3f},
            PodCut{{0.0f, 0.960f, 0.272f}, 0.060f, 0.036f, 0.045f, 2.2f}};
        const Pod pod = m_cycle.body(apron, 0.012f);
        pod.addTo(m_body, m_cycle.pod(22, 36, {Finish::PAINT}));
        pod.addPatch(
            m_body,
            {.m_around = 0.25f, .m_along = 0.52f, .m_halfAround = 0.215f, .m_halfAlong = 0.45f, .m_squareness = 4.0f},
            m_segments,
            0.003f,
            {Finish::TRIM});
        if (m_cycle.m_detail.m_isFar) {
            return;
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            if (!m_plan.m_lampSteers) {
                pod.addPatch(
                    side,
                    {.m_around = 0.858f,
                     .m_along = 0.655f,
                     .m_halfAround = 0.066f,
                     .m_halfAlong = 0.058f,
                     .m_squareness = 2.6f,
                     .m_isUpright = true},
                    m_segments,
                    0.003f,
                    headLampOf(m_cycle));
            }
            pod.addPatch(
                side,
                {.m_around = 0.905f,
                 .m_along = 0.50f,
                 .m_halfAround = 0.040f,
                 .m_halfAlong = 0.030f,
                 .m_squareness = 2.6f},
                m_segments,
                0.003f,
                {Finish::INDICATOR});
        });
        if (m_cycle.m_recipe.m_grille != Grille::NONE) {
            pod.addPatch(
                m_body,
                {.m_around = 0.75f,
                 .m_along = 0.475f,
                 .m_halfAround = 0.075f,
                 .m_halfAlong = 0.050f,
                 .m_squareness = 3.0f},
                m_segments,
                0.002f,
                {Finish::TRIM});
        }
        if (m_cycle.m_detail.m_hasMarks) {
            const Vec3 lid = m_cycle.at(0.0f, 0.700f, 0.272f);
            m_body.addBox(lid, {0.110f, 0.070f, 0.008f}, 0.012f, 2, {Finish::TRIM});
            const Vec3 hook = m_cycle.at(0.0f, 0.800f, 0.250f);
            m_body.addBox(hook, {0.014f, 0.010f, 0.022f}, 0.006f, 1, {Finish::STEEL});
        }
        addScreen();
    }

    void addScreen() {
        const Windshield kind = m_cycle.m_recipe.m_windshield;
        if (kind == Windshield::NONE) {
            return;
        }
        const float rise = kind == Windshield::TALL ? 0.30f : 0.05f;
        const ShellMesh mesh{
            .m_columns = m_cycle.pieces(14, 4),
            .m_rows = m_cycle.pieces(8, 3),
            .m_outside = {kind == Windshield::TALL ? Finish::GLASS : Finish::TRIM},
            .m_inside = {kind == Windshield::TALL ? Finish::GLASS : Finish::TRIM}};
        PartDraft& part = m_cycle.m_parts[Part::STEERING_WHEEL];
        addShell(kind == Windshield::TALL ? part.m_glass : part.m_solid, mesh, [&](float across, float down) {
            const float side = 1.0f - 2.0f * across;
            const float wide =
                kind == Windshield::TALL ? std::lerp(0.185f, 0.150f, down) : std::lerp(0.090f, 0.140f, down);
            const float height = std::lerp(1.120f + rise, 1.020f, down) - 0.050f * side * side * (1.0f - down);
            const float along =
                std::lerp(kind == Windshield::TALL ? 0.300f : 0.330f, 0.385f, down) - 0.080f * side * side;
            return m_cycle.m_space.onHead({side * wide, height, along});
        });
    }

    void addFloor() {
        const std::array floor{
            PodCut{{0.0f, 0.268f, -0.260f}, 0.130f, 0.022f, 0.090f, 3.6f},
            PodCut{{0.0f, 0.268f, -0.100f}, 0.158f, 0.024f, 0.110f, 3.6f},
            PodCut{{0.0f, 0.268f, 0.120f}, 0.165f, 0.024f, 0.110f, 3.6f},
            PodCut{{0.0f, 0.275f, 0.300f}, 0.140f, 0.024f, 0.080f, 3.2f}};
        const Pod pod = m_cycle.body(floor, 0.012f);
        pod.addTo(m_body, m_cycle.pod(10, 24, {Finish::PAINT}));
        pod.addPatch(
            m_body,
            {.m_around = 0.25f, .m_along = 0.52f, .m_halfAround = 0.150f, .m_halfAlong = 0.46f, .m_squareness = 6.0f},
            m_segments,
            0.004f,
            {Finish::TRIM});
        if (m_cycle.m_detail.m_hasTrifles) {
            for (const float along : evenly(-0.09f, 0.19f, 6)) {
                addBothSides(m_body, [&](MeshDraft& side) {
                    side.addBox(
                        m_cycle.at(0.085f, 0.297f, along), {0.050f, 0.004f, 0.009f}, 0.003f, 1, {Finish::RUBBER});
                });
            }
        }
    }

    /// The bodywork below the saddle.
    void addBack() {
        const std::array back{
            PodCut{{0.0f, 0.655f, -0.930f}, 0.050f, 0.040f, 0.045f, 2.4f},
            PodCut{{0.0f, 0.645f, -0.830f}, 0.108f, 0.070f, 0.085f, 2.5f},
            PodCut{{0.0f, 0.615f, -0.650f}, 0.152f, 0.105f, 0.130f, 2.6f},
            PodCut{{0.0f, 0.565f, -0.460f}, 0.170f, 0.140f, 0.185f, 2.7f},
            PodCut{{0.0f, 0.500f, -0.300f}, 0.162f, 0.212f, 0.215f, 2.8f},
            PodCut{{0.0f, 0.460f, -0.185f}, 0.128f, 0.236f, 0.185f, 2.8f},
            PodCut{{0.0f, 0.440f, -0.135f}, 0.095f, 0.225f, 0.150f, 2.8f}};
        const Pod pod = m_cycle.body(back, 0.010f);
        pod.addTo(m_body, m_cycle.pod(20, 32, {Finish::PAINT}));
        addBothSides(m_body, [&](MeshDraft& side) {
            pod.addPatch(
                side,
                {.m_around = 0.0f,
                 .m_along = 0.090f,
                 .m_halfAround = 0.085f,
                 .m_halfAlong = 0.075f,
                 .m_squareness = 2.4f},
                m_segments,
                0.003f,
                tailLampOf(m_cycle));
            if (m_cycle.m_detail.m_hasMarks) {
                pod.addPatch(
                    side,
                    {.m_around = 0.90f,
                     .m_along = 0.10f,
                     .m_halfAround = 0.030f,
                     .m_halfAlong = 0.060f,
                     .m_squareness = 2.4f},
                    m_segments,
                    0.004f,
                    {Finish::INDICATOR});
                addRod(
                    side,
                    m_cycle.at(0.150f, 0.300f, -0.330f),
                    m_cycle.at(0.225f, 0.300f, -0.330f),
                    {0.012f, 0.012f},
                    8,
                    {Finish::RUBBER});
            }
            const std::array rail{
                m_cycle.at(0.095f, 0.735f, -0.660f),
                m_cycle.at(0.120f, 0.765f, -0.780f),
                m_cycle.at(0.095f, 0.785f, -0.930f),
                m_cycle.at(0.0f, 0.790f, -0.965f)};
            side.addTube(smoothLine(rail, m_cycle.pieces(5, 2)), 0.0105f, m_cycle.pieces(10, 3), {Finish::TRIM});
        });
        const std::array guard{
            PodCut{{0.0f, 0.500f, -0.935f}, 0.060f, 0.008f, 0.008f, 3.0f},
            PodCut{{0.0f, 0.545f, -0.880f}, 0.072f, 0.010f, 0.014f, 3.0f},
            PodCut{{0.0f, 0.580f, -0.760f}, 0.078f, 0.012f, 0.020f, 3.0f}};
        m_cycle.body(guard, 0.004f).addTo(m_body, m_cycle.pod(8, 14, {Finish::TRIM}));
    }

    /// The saddle, which is the lid of the room beneath it.
    void addSaddle() {
        const std::array saddle{
            PodCut{{0.0f, 0.796f, -0.865f}, 0.080f, 0.026f, 0.050f, 2.6f},
            PodCut{{0.0f, 0.790f, -0.760f}, 0.128f, 0.040f, 0.060f, 2.8f},
            PodCut{{0.0f, 0.772f, -0.600f}, 0.146f, 0.040f, 0.060f, 2.8f},
            PodCut{{0.0f, 0.748f, -0.490f}, 0.150f, 0.032f, 0.060f, 2.8f},
            PodCut{{0.0f, 0.742f, -0.360f}, 0.142f, 0.036f, 0.060f, 2.8f},
            PodCut{{0.0f, 0.736f, -0.210f}, 0.104f, 0.036f, 0.060f, 2.6f},
            PodCut{{0.0f, 0.722f, -0.120f}, 0.060f, 0.026f, 0.045f, 2.4f}};
        m_cycle.body(saddle, 0.012f).addTo(m_cycle[Part::BOOT], m_cycle.pod(20, 26, {Finish::SEAT}));
    }

    /// The cover of the handlebars, with the instruments.
    void addCowl() {
        MeshDraft& steered = m_cycle[Part::STEERING_WHEEL];
        const std::array cowl{
            PodCut{{0.0f, 1.012f, 0.120f}, 0.090f, 0.022f, 0.026f, 2.6f},
            PodCut{{0.0f, 1.022f, 0.180f}, 0.158f, 0.036f, 0.042f, 2.6f},
            PodCut{{0.0f, 1.028f, 0.250f}, 0.176f, 0.044f, 0.060f, 2.5f},
            PodCut{{0.0f, 1.028f, 0.320f}, 0.120f, 0.040f, 0.060f, 2.4f},
            PodCut{{0.0f, 1.020f, 0.365f}, 0.060f, 0.022f, 0.035f, 2.3f}};
        const Pod pod = m_cycle.head(cowl, 0.008f);
        pod.addTo(steered, m_cycle.pod(14, 28, {Finish::PAINT}));
        addRod(
            steered,
            m_cycle.onHead(0.0f, -0.05f, 0.0f),
            m_cycle.onHead(0.0f, 0.06f, 0.0f),
            {0.040f, 0.045f},
            m_cycle.pieces(14, 3),
            {Finish::TRIM});
        if (m_plan.m_lampSteers) {
            addLampPod(
                steered,
                m_plan.m_headLamp + Vec3{0.0f, 0.0f, 0.030f},
                lookingAhead(),
                {0.074f, 0.074f, 0.070f},
                m_cycle,
                headLampOf(m_cycle),
                {m_cycle.m_recipe.m_brightTrim > 0.5f ? Finish::BRIGHT : Finish::TRIM});
        }
        if (m_cycle.m_detail.m_hasMarks) {
            const Quat lean = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.95f);
            const Vec3 dash = m_cycle.m_space.onHead({0.0f, 1.070f, 0.205f});
            steered.addBox(dash, {0.080f, 0.044f, 0.012f}, 0.010f, 2, {Finish::TRIM}, lean);
            addPane(steered, {dash - rotate(lean, {0.0f, 0.0f, 0.014f}), lean}, 0.064f, 0.032f, {Finish::SCREEN});
        }
    }

    void addFront() {
        const Vec3 axle = m_cycle.m_frame.wheelMiddle(0, true);
        const float radius = m_cycle.m_frame.frontAxle().m_wheelRadius;
        addFork(
            m_cycle,
            {.m_across = 0.086f,
             .m_ahead = 0.030f,
             .m_upperRadius = 0.021f,
             .m_lowerRadius = 0.0165f,
             .m_top = -0.12f,
             .m_upperEnd = -0.44f,
             .m_yokes = {-0.14f, -0.36f}});
        addCaliper(m_cycle.m_frontHub, axle, discPlace(m_cycle.m_frame), DISC_RADIUS, -1.30f, m_cycle);
        addMudguard(
            m_cycle.m_frontHub,
            {.m_middle = axle,
             .m_radius = radius + 0.024f,
             .m_halfWide = 0.5f * m_cycle.m_frame.frontAxle().m_tyreWidth + 0.016f,
             .m_drop = 0.060f,
             .m_from = -1.55f,
             .m_to = 0.75f},
            m_cycle,
            {Finish::PAINT});
    }

    /// The engine, which swings along with the rear wheel.
    void addEngine() {
        MeshDraft& hub = m_cycle.m_rearHub;
        const std::array gearbox{
            PodCut{{0.112f, 0.243f, -0.745f}, 0.026f, 0.055f, 0.055f, 2.6f},
            PodCut{{0.116f, 0.246f, -0.660f}, 0.034f, 0.076f, 0.072f, 2.8f},
            PodCut{{0.116f, 0.262f, -0.480f}, 0.040f, 0.070f, 0.066f, 3.0f},
            PodCut{{0.110f, 0.285f, -0.330f}, 0.040f, 0.076f, 0.070f, 3.0f},
            PodCut{{0.080f, 0.310f, -0.220f}, 0.036f, 0.056f, 0.056f, 2.8f}};
        m_cycle.body(gearbox, 0.012f).addTo(hub, m_cycle.pod(14, 20, {Finish::ENGINE}));
        const std::array crankcase{
            PodCut{{0.0f, 0.300f, -0.370f}, 0.085f, 0.070f, 0.070f, 3.0f},
            PodCut{{0.0f, 0.310f, -0.260f}, 0.095f, 0.075f, 0.080f, 3.0f},
            PodCut{{0.0f, 0.320f, -0.140f}, 0.070f, 0.055f, 0.055f, 3.0f}};
        m_cycle.body(crankcase, 0.010f).addTo(hub, m_cycle.pod(8, 16, {Finish::ENGINE}));
        if (m_cycle.m_detail.m_hasMarks) {
            for (const float along : {-0.600f, -0.370f}) {
                const std::array lid{
                    LathePoint{0.058f, -0.02f},
                    LathePoint{0.056f, 0.008f},
                    LathePoint{0.046f, 0.012f},
                    LathePoint{0.0f, 0.012f}};
                hub.addSmoothLathe(
                    m_cycle.at(0.150f, 0.266f, along), {1.0f, 0.0f, 0.0f}, lid, m_cycle.pieces(24, 8), {Finish::TRIM});
            }
            const std::array filter{
                PodCut{{0.110f, 0.385f, -0.640f}, 0.030f, 0.038f, 0.036f, 3.4f},
                PodCut{{0.112f, 0.385f, -0.440f}, 0.032f, 0.044f, 0.040f, 3.4f}};
            m_cycle.body(filter, 0.014f).addTo(hub, m_cycle.pod(4, 16, {Finish::TRIM}));
        }
        const Vec3 axle = m_cycle.m_frame.wheelMiddle(1, true);
        addRod(
            hub,
            axle - Vec3{0.110f, 0.0f, 0.0f},
            axle + Vec3{0.110f, 0.0f, 0.0f},
            {0.014f, 0.014f},
            8,
            {Finish::STEEL});
        addExhausts(hub, m_cycle, m_plan, 0.92f, {{-0.04f, 0.250f, -0.180f}, {-0.10f, 0.200f, -0.260f}});
        addBothSides(m_cycle[Part::BODY], [&](MeshDraft& side) {
            addDamper(side, m_cycle.at(0.112f, 0.560f, -0.700f), m_cycle.at(0.128f, 0.300f, -0.725f), m_cycle);
        });
    }

    CycleDraft& m_cycle;
    const CyclePlan& m_plan;
    MeshDraft& m_body;
    std::size_t m_segments = 28;
};

}  // namespace

void addScooter(CycleDraft& cycle, const CyclePlan& plan) {
    Scooter(cycle, plan).build();
}

}  // namespace MakersDozen::Vehicles
