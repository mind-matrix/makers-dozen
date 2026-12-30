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

constexpr float DISC_RADIUS = 0.160f;
constexpr float REAR_DISC_RADIUS = 0.110f;

/// Puts the bodywork of a racing motorcycle around its engine.
class RacingBike final {
public:
    RacingBike(CycleDraft& cycle, const CyclePlan& plan) :
            m_cycle(cycle),
            m_plan(plan),
            m_body(cycle[Part::BODY]),
            m_nose(cycle.body(
                std::array{
                    PodCut{{0.0f, 0.825f, 0.425f}, 0.205f, 0.092f, 0.150f, 2.7f},
                    PodCut{{0.0f, 0.822f, 0.520f}, 0.210f, 0.098f, 0.165f, 2.7f},
                    PodCut{{0.0f, 0.812f, 0.640f}, 0.186f, 0.080f, 0.150f, 2.6f},
                    PodCut{{0.0f, 0.795f, 0.730f}, 0.146f, 0.052f, 0.118f, 2.5f},
                    PodCut{{0.0f, 0.770f, 0.795f}, 0.092f, 0.022f, 0.070f, 2.4f}},
                0.018f)) {
    }

    void build() {
        addNose();
        addScreen();
        addSides();
        addTank();
        addTail();
        addFrame();
        addMotor(
            m_cycle,
            {.m_middle = {0.0f, 0.40f, 0.0f},
             .m_half = {0.150f, 0.125f, 0.205f},
             .m_head = {0.0f, 0.66f, 0.17f},
             .m_halfWide = 0.150f,
             .m_halfDeep = 0.085f});
        addPegs(m_cycle, 0.150f);
        addExhausts(
            m_body,
            m_cycle,
            m_plan,
            0.82f,
            {{-0.05f, 0.56f, 0.27f}, {-0.05f, 0.34f, 0.33f}, {-0.05f, 0.215f, 0.20f}, {-0.07f, 0.215f, -0.02f}});
        addFront();
        addSwingarm(m_cycle, REAR_DISC_RADIUS, {Finish::STEEL});
        addHugger();
        addHandlebars(m_cycle, m_cycle.onHead(0.105f, -0.055f, 0.030f));
        addMirrors(m_cycle, m_plan, {Finish::PAINT});
        addPlateHolder(m_cycle, m_plan.m_plateFoot, m_plan.m_plate);
        addLuggage(m_cycle, m_cycle.at(0.0f, 0.86f, -0.40f), m_cycle.at(0.0f, 0.93f, -0.80f), 0.085f);
    }

private:
    void addNose() {
        PodMesh mesh = m_cycle.pod(16, 32, {Finish::PAINT});
        mesh.m_firstEnd = Dress{Finish::TRIM};
        m_nose.addTo(m_body, mesh);
        const std::size_t segments = m_cycle.pieces(28, 8);
        addBothSides(m_body, [&](MeshDraft& side) {
            m_nose.addPatch(
                side,
                {.m_around = 0.045f,
                 .m_along = 0.79f,
                 .m_halfAround = 0.052f,
                 .m_halfAlong = 0.135f,
                 .m_squareness = 2.5f},
                segments,
                0.0025f,
                headLampOf(m_cycle));
            if (!m_cycle.m_detail.m_isFar) {
                m_nose.addPatch(
                    side,
                    {.m_around = -0.085f,
                     .m_along = 0.80f,
                     .m_halfAround = 0.028f,
                     .m_halfAlong = 0.15f,
                     .m_squareness = 3.0f},
                    segments,
                    0.0015f,
                    {Finish::TRIM});
            }
        });
        if (!m_cycle.m_detail.m_isFar) {
            m_nose.addPatch(
                m_body,
                {.m_around = 0.75f,
                 .m_along = 0.90f,
                 .m_halfAround = 0.10f,
                 .m_halfAlong = 0.085f,
                 .m_squareness = 3.0f},
                segments,
                0.0015f,
                {Finish::TRIM});
        }
        if (!m_cycle.m_detail.m_hasMarks) {
            return;
        }
        const Quat towardsRider = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.65f);
        const Vec3 dash = m_cycle.at(0.0f, 0.925f, 0.49f);
        m_body.addBox(dash, {0.082f, 0.048f, 0.012f}, 0.008f, 2, {Finish::TRIM}, towardsRider);
        addPane(
            m_body,
            {dash - rotate(towardsRider, {0.0f, 0.0f, 0.014f}), towardsRider},
            0.068f,
            0.038f,
            {Finish::SCREEN});
    }

    void addScreen() {
        const Windshield kind = m_cycle.m_recipe.m_windshield;
        if (kind == Windshield::NONE) {
            return;
        }
        const float rise = kind == Windshield::TALL ? 0.09f : 0.0f;
        MeshDraft& glass = m_cycle.m_parts[Part::BODY].m_glass;
        const ShellMesh mesh{
            .m_columns = m_cycle.pieces(14, 4),
            .m_rows = m_cycle.pieces(9, 3),
            .m_thickness = 0.003f,
            .m_outside = {Finish::GLASS},
            .m_inside = {Finish::GLASS}};
        addShell(glass, mesh, [&](float across, float down) {
            const float side = 1.0f - 2.0f * across;
            const float half = std::lerp(0.105f, 0.150f, std::sqrt(down));
            const float bow = 1.0f - side * side;
            const float height = std::lerp(1.075f + rise, 0.852f, down) - 0.075f * (1.0f - bow) * (1.0f - 0.3f * down);
            const float along = std::lerp(0.385f, 0.705f, std::pow(down, 1.25f)) - 0.115f * (1.0f - bow);
            return m_cycle.at(side * half, height, along);
        });
    }

    /// The panels that run from the nose down around the engine, one above the other, and the pan below them.
    void addSides() {
        addBothSides(m_body, [&](MeshDraft& side) {
            addSide(side, 0.0f, 0.485f, 10);
            addSide(side, 0.505f, 1.0f, 12);
            if (m_cycle.m_detail.m_hasMarks) {
                addVent(side);
            }
        });
        const std::array pan{
            PodCut{{0.0f, 0.190f, -0.300f}, 0.070f, 0.030f, 0.040f, 2.8f},
            PodCut{{0.0f, 0.192f, -0.140f}, 0.092f, 0.045f, 0.056f, 2.8f},
            PodCut{{0.0f, 0.198f, 0.100f}, 0.092f, 0.060f, 0.056f, 2.8f},
            PodCut{{0.0f, 0.225f, 0.270f}, 0.064f, 0.050f, 0.048f, 2.6f}};
        m_cycle.body(pan, 0.02f).addTo(m_body, m_cycle.pod(12, 20, {Finish::PAINT}));
        const Vec3 cooler = m_cycle.at(0.0f, 0.50f, 0.36f);
        const Quat lean = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.25f);
        m_body.addBox(cooler, {0.165f, 0.155f, 0.016f}, 0.0f, 0, {Finish::TRIM}, lean, 0.5f);
    }

    /// The part of the left side from `from` to `to`, on the way from its top at 0 to its foot at 1.
    void addSide(MeshDraft& side, float from, float to, std::size_t rows) {
        const Curve front(
            {{0.0f, 0.690f}, {0.22f, 0.590f}, {0.48f, 0.470f}, {0.78f, 0.390f}, {0.92f, 0.330f}, {1.0f, 0.215f}});
        const Curve rear(
            {{0.0f, 0.200f},
             {0.10f, 0.105f},
             {0.24f, 0.050f},
             {0.42f, 0.090f},
             {0.56f, 0.040f},
             {0.78f, -0.120f},
             {1.0f, -0.330f}});
        const Curve out({{0.0f, 0.180f}, {0.20f, 0.226f}, {0.48f, 0.216f}, {0.78f, 0.172f}, {1.0f, 0.092f}});
        const ShellMesh mesh{
            .m_columns = m_cycle.pieces(16, 4),
            .m_rows = m_cycle.pieces(rows, 3),
            .m_thickness = 0.005f,
            .m_outside = {Finish::PAINT}};
        addShell(side, mesh, [&](float across, float share) {
            const float down = std::lerp(from, to, share);
            const float bulge = 0.018f * std::sin(std::numbers::pi_v<float> * across);
            const float narrow = 0.056f * across * across * across;
            const float crease = 0.012f * std::exp(-std::pow((down - 0.30f + 0.16f * (1.0f - across)) / 0.06f, 2.0f));
            const float step = from > 0.0f ? -0.007f : 0.0f;
            return m_cycle.at(
                out.at(down) + bulge - narrow + crease + step,
                std::lerp(0.790f, 0.150f, down),
                std::lerp(rear.at(down), front.at(down), across));
        });
    }

    /// The opening behind the front wheel through which hot air leaves.
    void addVent(MeshDraft& side) {
        const Vec3 middle = m_cycle.at(0.235f, 0.545f, 0.255f);
        for (const float up : {-0.030f, 0.0f, 0.030f}) {
            side.addBox(
                middle + Vec3{0.0f, up, -0.4f * up},
                {0.008f, 0.0075f, 0.068f},
                0.004f,
                1,
                {Finish::TRIM},
                Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.30f) * Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.10f));
        }
    }

    void addTank() {
        const std::array tank{
            PodCut{{0.0f, 0.800f, -0.150f}, 0.075f, 0.040f, 0.060f, 2.4f},
            PodCut{{0.0f, 0.822f, -0.070f}, 0.112f, 0.078f, 0.090f, 2.6f},
            PodCut{{0.0f, 0.835f, 0.040f}, 0.160f, 0.122f, 0.115f, 2.7f},
            PodCut{{0.0f, 0.838f, 0.160f}, 0.176f, 0.128f, 0.115f, 2.7f},
            PodCut{{0.0f, 0.835f, 0.275f}, 0.152f, 0.092f, 0.110f, 2.6f},
            PodCut{{0.0f, 0.825f, 0.355f}, 0.098f, 0.050f, 0.090f, 2.4f}};
        const Pod pod = m_cycle.body(tank, 0.012f);
        pod.addTo(m_body, m_cycle.pod(16, 28, {Finish::PAINT}));
        if (!m_cycle.m_detail.m_hasMarks) {
            return;
        }
        pod.addPatch(
            m_body,
            {.m_around = 0.25f, .m_along = 0.62f, .m_halfAround = 0.052f, .m_halfAlong = 0.065f},
            20,
            0.004f,
            {Finish::TRIM});
        pod.addPatch(
            m_body,
            {.m_around = 0.25f, .m_along = 0.62f, .m_halfAround = 0.036f, .m_halfAlong = 0.045f},
            20,
            0.008f,
            {Finish::STEEL});
        pod.addPatch(
            m_body,
            {.m_around = 0.25f, .m_along = 0.17f, .m_halfAround = 0.075f, .m_halfAlong = 0.12f, .m_squareness = 3.0f},
            20,
            0.0015f,
            {Finish::TRIM});
    }

    void addTail() {
        const std::array saddle{
            PodCut{{0.0f, 0.812f, -0.460f}, 0.098f, 0.030f, 0.030f, 2.6f},
            PodCut{{0.0f, 0.795f, -0.360f}, 0.128f, 0.038f, 0.035f, 2.8f},
            PodCut{{0.0f, 0.793f, -0.240f}, 0.118f, 0.042f, 0.035f, 2.8f},
            PodCut{{0.0f, 0.800f, -0.125f}, 0.070f, 0.040f, 0.030f, 2.4f}};
        m_cycle.body(saddle, 0.010f).addTo(m_body, m_cycle.pod(12, 20, {Finish::SEAT}));
        const std::array tail{
            PodCut{{0.0f, 0.918f, -0.900f}, 0.036f, 0.016f, 0.016f, 2.4f},
            PodCut{{0.0f, 0.900f, -0.780f}, 0.074f, 0.036f, 0.038f, 2.6f},
            PodCut{{0.0f, 0.868f, -0.620f}, 0.108f, 0.052f, 0.062f, 2.8f},
            PodCut{{0.0f, 0.806f, -0.460f}, 0.124f, 0.032f, 0.068f, 2.8f},
            PodCut{{0.0f, 0.768f, -0.280f}, 0.124f, 0.024f, 0.062f, 2.8f},
            PodCut{{0.0f, 0.760f, -0.100f}, 0.118f, 0.030f, 0.052f, 2.8f},
            PodCut{{0.0f, 0.765f, 0.080f}, 0.120f, 0.040f, 0.040f, 2.6f}};
        const Pod pod = m_cycle.body(tail, 0.008f);
        pod.addTo(m_body, m_cycle.pod(16, 24, {Finish::PAINT}));
        const std::size_t segments = m_cycle.pieces(24, 8);
        if (!m_cycle.m_detail.m_isFar) {
            pod.addPatch(
                m_body,
                {.m_around = 0.25f,
                 .m_along = 0.30f,
                 .m_halfAround = 0.13f,
                 .m_halfAlong = 0.13f,
                 .m_squareness = 3.0f},
                segments,
                0.010f,
                {Finish::SEAT});
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            pod.addPatch(
                side,
                {.m_around = 0.02f,
                 .m_along = 0.060f,
                 .m_halfAround = 0.10f,
                 .m_halfAlong = 0.055f,
                 .m_squareness = 2.4f},
                segments,
                0.0025f,
                tailLampOf(m_cycle));
        });
    }

    /// The two beams from the head to where the rear arm is hinged.
    void addFrame() {
        addBothSides(m_body, [&](MeshDraft& side) {
            const std::array beam{
                PodCut{{0.112f, 0.360f, -0.200f}, 0.016f, 0.036f, 0.036f, 3.4f},
                PodCut{{0.122f, 0.480f, -0.170f}, 0.018f, 0.036f, 0.040f, 3.4f},
                PodCut{{0.138f, 0.620f, -0.060f}, 0.019f, 0.040f, 0.044f, 3.4f},
                PodCut{{0.142f, 0.715f, 0.120f}, 0.018f, 0.044f, 0.046f, 3.4f},
                PodCut{{0.070f, 0.780f, 0.380f}, 0.017f, 0.042f, 0.042f, 3.4f}};
            m_cycle.body(beam, 0.004f).addTo(side, m_cycle.pod(12, 12, {Finish::ENGINE}));
        });
        const std::array airbox{
            PodCut{{0.0f, 0.690f, -0.200f}, 0.070f, 0.050f, 0.060f, 3.0f},
            PodCut{{0.0f, 0.700f, -0.040f}, 0.110f, 0.070f, 0.100f, 3.0f},
            PodCut{{0.0f, 0.710f, 0.340f}, 0.110f, 0.070f, 0.110f, 3.0f}};
        m_cycle.body(airbox).addTo(m_body, m_cycle.pod(3, 12, {Finish::TRIM}));
    }

    void addFront() {
        const Vec3 axle = m_cycle.m_frame.wheelMiddle(0, true);
        const float across = discPlace(m_cycle.m_frame);
        addFork(m_cycle, {.m_across = across + 0.036f, .m_ahead = 0.028f, .m_upperEnd = -0.285f});
        addBothSides(
            m_cycle.m_frontHub, [&](MeshDraft& side) { addCaliper(side, axle, across, DISC_RADIUS, -1.12f, m_cycle); });
        const float radius = m_cycle.m_frame.frontAxle().m_wheelRadius;
        addMudguard(
            m_cycle.m_frontHub,
            {.m_middle = axle,
             .m_radius = radius + 0.026f,
             .m_halfWide = 0.5f * m_cycle.m_frame.frontAxle().m_tyreWidth + 0.012f,
             .m_drop = 0.055f,
             .m_from = -1.25f,
             .m_to = 0.55f},
            m_cycle,
            {Finish::PAINT});
    }

    /// The small mudguard that goes along with the rear wheel.
    void addHugger() {
        if (m_cycle.m_detail.m_isFar) {
            return;
        }
        const Axle& rear = m_cycle.m_frame.lastAxle();
        addMudguard(
            m_cycle.m_rearHub,
            {.m_middle = m_cycle.m_frame.wheelMiddle(1, true),
             .m_radius = rear.m_wheelRadius + 0.018f,
             .m_halfWide = 0.46f * rear.m_tyreWidth,
             .m_drop = 0.030f,
             .m_from = 0.10f,
             .m_to = 0.92f},
            m_cycle,
            {Finish::TRIM});
    }

    CycleDraft& m_cycle;
    const CyclePlan& m_plan;
    MeshDraft& m_body;
    Pod m_nose;
};

}  // namespace

void addRacingBike(CycleDraft& cycle, const CyclePlan& plan) {
    RacingBike(cycle, plan).build();
}

}  // namespace MakersDozen::Vehicles
