#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "CycleBodies.h"
#include "CycleChassis.h"
#include "MakersDozen/Vehicles/Curve.h"
#include "Moulding.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float TUBE_RADIUS = 0.0150f;
constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
/// Half the width of the usual body between the wheels, how far out the outer sides of the usual tyres are, and how
/// high those are.
constexpr float MIDDLE = 0.17f;
constexpr float FRONT_OUTSIDE = 0.5525f;
constexpr float REAR_OUTSIDE = 0.5825f;
constexpr float TYRE_TOP = 0.590f;

/// Puts the bodywork of a quad bike around its engine.
class QuadBike final {
public:
    QuadBike(CycleDraft& cycle, const CyclePlan& plan) :
            m_cycle(cycle),
            m_plan(plan),
            m_body(cycle[Part::BODY]),
            m_isNear(cycle.m_detail.m_hasMarks),
            m_isFar(cycle.m_detail.m_isFar) {
    }

    void build() {
        addHood();
        addFrontWings();
        addRearWings();
        addSaddle();
        addSides();
        addFace();
        addTail();
        addFrame();
        addEngine();
        addFootrests();
        addArms();
        addBar();
        addRacks();
        addCowl();
        addHandlebars(m_cycle, m_cycle.onHead(0.0f, 0.055f, 0.0f));
        addMirrors(m_cycle, m_plan, MirrorKind::OVAL, {Finish::TRIM}, metal(Metal::BLACK));
        addPlateHolder(m_cycle, m_plan.m_plateFoot, m_plan.m_plate);
    }

private:
    [[nodiscard]] std::vector<Vec3> line(std::initializer_list<Vec3> knots) const {
        std::vector<Vec3> moved;
        for (const Vec3& knot : knots) {
            moved.push_back(m_cycle.at(knot.x, knot.y, knot.z));
        }
        return smoothLine(moved, m_cycle.pieces(4, 1));
    }

    [[nodiscard]] Skin skinOf(std::vector<SkinLine> lines) const {
        for (SkinLine& line : lines) {
            for (Vec3& point : line.m_points) {
                point = m_cycle.at(point.x, point.y, point.z);
            }
        }
        return Skin(std::move(lines));
    }

    /// Where a place on the mudguards of the usual quad bike is above the wheels of this one.
    [[nodiscard]] Vec3 onWing(const Vec3& place, bool isFront) const {
        const VehicleFrame& frame = m_cycle.m_frame;
        const Axle& axle = isFront ? frame.frontAxle() : frame.lastAxle();
        const Vec3 at = m_cycle.at(std::min(place.x, MIDDLE), place.y, place.z);
        const float outside = axle.m_across + 0.5f * axle.m_tyreWidth;
        const float out = std::max(place.x - MIDDLE, 0.0f) / ((isFront ? FRONT_OUTSIDE : REAR_OUTSIDE) - MIDDLE);
        const float raised = 2.0f * axle.m_wheelRadius - TYRE_TOP - (at.y - place.y);
        return at + Vec3{out * (outside - m_cycle.at(MIDDLE, 0.0f, 0.0f).x), std::max(raised, 0.0f), 0.0f};
    }

    [[nodiscard]] Skin wingOf(std::vector<SkinLine> lines, bool isFront) const {
        for (SkinLine& line : lines) {
            for (Vec3& point : line.m_points) {
                point = onWing(point, isFront);
            }
        }
        return Skin(std::move(lines));
    }

    /// Lays a strip of the second colour on `skin`, from `from` to `to` lines across it and along its points.
    void addStripe(MeshDraft& side, const Skin& skin, Vec2 from, Vec2 to, float slant) const {
        const ShellMesh mesh{
            .m_columns = m_cycle.pieces(6, 2), .m_rows = m_cycle.pieces(22, 5), .m_outside = {Finish::CARGO}};
        addShell(side, mesh, [&](float across, float down) {
            const float wide = 1.0f - 0.75f * down;
            const float line = std::lerp(from.x, to.x, 0.5f + (across - 0.5f) * wide);
            const SheetPoint point = skin.at(line, std::lerp(from.y, to.y, down) + slant * (across - 0.5f));
            return point.m_position + point.m_normal * 0.0022f;
        });
    }

    /// The tank and the bonnet ahead of it.
    void addHood() {
        const std::vector<SkinLine> lines{
            {{{0.0f, 0.850f, 0.020f},
              {0.0f, 0.900f, 0.050f},
              {0.0f, 0.928f, 0.120f},
              {0.0f, 0.926f, 0.220f},
              {0.0f, 0.892f, 0.340f},
              {0.0f, 0.846f, 0.480f},
              {0.0f, 0.808f, 0.620f},
              {0.0f, 0.768f, 0.760f},
              {0.0f, 0.724f, 0.880f},
              {0.0f, 0.684f, 0.975f}}},
            {{{0.040f, 0.848f, 0.020f},
              {0.050f, 0.894f, 0.050f},
              {0.078f, 0.921f, 0.120f},
              {0.090f, 0.919f, 0.220f},
              {0.090f, 0.886f, 0.340f},
              {0.088f, 0.841f, 0.480f},
              {0.086f, 0.803f, 0.620f},
              {0.080f, 0.763f, 0.760f},
              {0.068f, 0.720f, 0.880f},
              {0.046f, 0.681f, 0.972f}},
             true},
            {{{0.070f, 0.830f, 0.020f},
              {0.090f, 0.862f, 0.050f},
              {0.128f, 0.884f, 0.120f},
              {0.146f, 0.878f, 0.220f},
              {0.146f, 0.842f, 0.340f},
              {0.140f, 0.800f, 0.480f},
              {0.134f, 0.768f, 0.620f},
              {0.124f, 0.732f, 0.760f},
              {0.106f, 0.694f, 0.880f},
              {0.074f, 0.664f, 0.964f}}},
            {{{0.084f, 0.780f, 0.020f},
              {0.108f, 0.795f, 0.050f},
              {0.150f, 0.808f, 0.120f},
              {0.170f, 0.806f, 0.220f},
              {0.172f, 0.792f, 0.340f},
              {0.168f, 0.776f, 0.480f},
              {0.162f, 0.756f, 0.620f},
              {0.150f, 0.724f, 0.760f},
              {0.128f, 0.688f, 0.880f},
              {0.090f, 0.656f, 0.956f}},
             true},
            {{{0.070f, 0.700f, 0.020f},
              {0.095f, 0.700f, 0.050f},
              {0.136f, 0.700f, 0.120f},
              {0.160f, 0.700f, 0.220f},
              {0.166f, 0.710f, 0.340f},
              {0.164f, 0.720f, 0.480f},
              {0.158f, 0.720f, 0.620f},
              {0.146f, 0.704f, 0.760f},
              {0.124f, 0.674f, 0.880f},
              {0.086f, 0.645f, 0.950f}}}};
        const Skin hood = skinOf(lines);
        addBothSides(m_body, [&](MeshDraft& side) {
            hood.addTo(side, m_cycle.skin(28, 4, {Finish::PAINT}, 0.004f));
            if (!m_isNear) {
                return;
            }
            for (const float along : {3.55f, 3.90f}) {
                const SheetPoint slot = hood.at(2.55f, along);
                side.addBox(
                    slot.m_position,
                    {0.004f, 0.008f, 0.030f},
                    0.003f,
                    m_cycle.pieces(2, 1),
                    {Finish::TRIM},
                    Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, 0.45f) * Quat::fromAxisAngle(LEFT, 0.35f));
            }
            for (const float along : {2.4f, 5.6f, 7.4f}) {
                const SheetPoint bolt = hood.at(2.80f, along);
                addBolt(
                    side,
                    m_cycle.m_detail,
                    bolt.m_position - bolt.m_normal * 0.002f,
                    bolt.m_normal,
                    0.0065f,
                    metal(Metal::BLACK));
            }
        });
        if (!m_isNear) {
            return;
        }
        const std::array cap{
            LathePoint{0.036f, -0.012f},
            LathePoint{0.036f, 0.016f},
            LathePoint{0.031f, 0.021f},
            LathePoint{0.012f, 0.021f},
            LathePoint{0.010f, 0.026f},
            LathePoint{0.0f, 0.026f}};
        m_body.addLathe(
            m_cycle.at(0.0f, 0.927f, 0.140f),
            normalize(Vec3{0.0f, 1.0f, -0.06f}),
            cap,
            m_cycle.pieces(22, 8),
            {Finish::TRIM});
    }

    void addFrontWings() {
        const std::vector<SkinLine> lines{
            {{{0.150f, 0.500f, 0.250f},
              {0.150f, 0.590f, 0.290f},
              {0.152f, 0.682f, 0.335f},
              {0.154f, 0.756f, 0.405f},
              {0.156f, 0.786f, 0.510f},
              {0.152f, 0.776f, 0.640f},
              {0.140f, 0.742f, 0.770f},
              {0.120f, 0.698f, 0.890f},
              {0.084f, 0.656f, 0.965f}}},
            {{{0.235f, 0.476f, 0.236f},
              {0.245f, 0.566f, 0.284f},
              {0.260f, 0.656f, 0.334f},
              {0.280f, 0.742f, 0.408f},
              {0.300f, 0.780f, 0.510f},
              {0.302f, 0.778f, 0.640f},
              {0.288f, 0.746f, 0.770f},
              {0.254f, 0.700f, 0.890f},
              {0.184f, 0.654f, 0.980f}}},
            {{{0.300f, 0.470f, 0.234f},
              {0.330f, 0.560f, 0.284f},
              {0.375f, 0.650f, 0.335f},
              {0.425f, 0.733f, 0.410f},
              {0.462f, 0.772f, 0.510f},
              {0.472f, 0.772f, 0.640f},
              {0.452f, 0.742f, 0.770f},
              {0.396f, 0.698f, 0.890f},
              {0.288f, 0.652f, 0.988f}},
             true},
            {{{0.322f, 0.460f, 0.240f},
              {0.358f, 0.548f, 0.292f},
              {0.408f, 0.634f, 0.346f},
              {0.466f, 0.712f, 0.420f},
              {0.508f, 0.748f, 0.512f},
              {0.520f, 0.748f, 0.640f},
              {0.498f, 0.720f, 0.768f},
              {0.436f, 0.678f, 0.884f},
              {0.318f, 0.638f, 0.978f}}},
            {{{0.318f, 0.448f, 0.250f},
              {0.356f, 0.530f, 0.306f},
              {0.408f, 0.612f, 0.362f},
              {0.468f, 0.688f, 0.432f},
              {0.512f, 0.722f, 0.514f},
              {0.524f, 0.722f, 0.640f},
              {0.502f, 0.696f, 0.762f},
              {0.440f, 0.656f, 0.874f},
              {0.320f, 0.620f, 0.968f}}}};
        addWing(wingOf(lines, true), {1.15f, 1.6f}, {1.85f, 7.2f});
    }

    void addRearWings() {
        const std::vector<SkinLine> lines{
            {{{0.080f, 0.792f, -0.960f},
              {0.110f, 0.802f, -0.890f},
              {0.126f, 0.806f, -0.780f},
              {0.132f, 0.798f, -0.640f},
              {0.136f, 0.768f, -0.510f},
              {0.140f, 0.704f, -0.415f},
              {0.144f, 0.605f, -0.350f},
              {0.148f, 0.500f, -0.310f},
              {0.150f, 0.430f, -0.290f}}},
            {{{0.190f, 0.786f, -0.985f},
              {0.240f, 0.798f, -0.900f},
              {0.268f, 0.804f, -0.780f},
              {0.276f, 0.794f, -0.640f},
              {0.270f, 0.758f, -0.505f},
              {0.254f, 0.690f, -0.410f},
              {0.236f, 0.592f, -0.345f},
              {0.222f, 0.490f, -0.305f},
              {0.212f, 0.420f, -0.286f}}},
            {{{0.300f, 0.778f, -0.995f},
              {0.376f, 0.790f, -0.905f},
              {0.420f, 0.796f, -0.780f},
              {0.434f, 0.786f, -0.640f},
              {0.422f, 0.750f, -0.503f},
              {0.392f, 0.682f, -0.407f},
              {0.352f, 0.584f, -0.343f},
              {0.318f, 0.482f, -0.304f},
              {0.292f, 0.412f, -0.285f}},
             true},
            {{{0.336f, 0.756f, -0.982f},
              {0.424f, 0.768f, -0.896f},
              {0.474f, 0.772f, -0.776f},
              {0.490f, 0.762f, -0.640f},
              {0.476f, 0.728f, -0.510f},
              {0.440f, 0.662f, -0.417f},
              {0.392f, 0.570f, -0.354f},
              {0.350f, 0.474f, -0.314f},
              {0.318f, 0.406f, -0.294f}}},
            {{{0.338f, 0.734f, -0.970f},
              {0.428f, 0.744f, -0.886f},
              {0.478f, 0.748f, -0.772f},
              {0.494f, 0.738f, -0.640f},
              {0.480f, 0.706f, -0.520f},
              {0.442f, 0.642f, -0.432f},
              {0.392f, 0.554f, -0.370f},
              {0.348f, 0.464f, -0.329f},
              {0.316f, 0.400f, -0.308f}}}};
        addWing(wingOf(lines, false), {1.85f, 5.6f}, {1.15f, 0.5f});
    }

    /// A mudguard at each side, with its lower edges and a stripe on it.
    void addWing(const Skin& wing, Vec2 from, Vec2 to) {
        addBothSides(m_body, [&](MeshDraft& side) {
            wing.addTo(side, m_cycle.skin(28, 3, {Finish::PAINT}, 0.005f));
            if (m_isNear) {
                addStripe(side, wing, from, to, 0.5f);
            }
            if (m_cycle.m_recipe.m_cladding == Cladding::ARCHES && !m_isFar) {
                std::vector<Vec3> edge;
                for (const float along : evenly(0.0f, 8.0f, m_cycle.pieces(26, 6))) {
                    edge.push_back(wing.at(4.0f, along).m_position);
                }
                side.addTube(edge, 0.0105f, m_cycle.pieces(10, 3), {Finish::TRIM});
            }
        });
    }

    void addSaddle() {
        const std::vector<SkinLine> lines{
            {{{0.0f, 0.838f, -0.806f},
              {0.0f, 0.866f, -0.770f},
              {0.0f, 0.872f, -0.640f},
              {0.0f, 0.856f, -0.480f},
              {0.0f, 0.846f, -0.320f},
              {0.0f, 0.850f, -0.180f},
              {0.0f, 0.872f, -0.060f},
              {0.0f, 0.900f, 0.030f},
              {0.0f, 0.896f, 0.070f}}},
            {{{0.0f, 0.837f, -0.806f},
              {0.090f, 0.860f, -0.766f},
              {0.116f, 0.865f, -0.640f},
              {0.124f, 0.849f, -0.480f},
              {0.118f, 0.839f, -0.320f},
              {0.100f, 0.843f, -0.180f},
              {0.078f, 0.865f, -0.060f},
              {0.054f, 0.893f, 0.030f},
              {0.0f, 0.892f, 0.070f}}},
            {{{0.0f, 0.822f, -0.805f},
              {0.124f, 0.834f, -0.760f},
              {0.154f, 0.836f, -0.640f},
              {0.164f, 0.820f, -0.480f},
              {0.156f, 0.811f, -0.320f},
              {0.134f, 0.816f, -0.180f},
              {0.106f, 0.836f, -0.060f},
              {0.078f, 0.864f, 0.030f},
              {0.0f, 0.876f, 0.071f}}},
            {{{0.0f, 0.794f, -0.800f},
              {0.128f, 0.796f, -0.756f},
              {0.160f, 0.792f, -0.640f},
              {0.170f, 0.780f, -0.480f},
              {0.162f, 0.772f, -0.320f},
              {0.140f, 0.776f, -0.180f},
              {0.114f, 0.792f, -0.060f},
              {0.084f, 0.815f, 0.030f},
              {0.0f, 0.846f, 0.070f}}}};
        const Skin saddle = skinOf(lines);
        addBothSides(m_body, [&](MeshDraft& side) {
            saddle.addTo(side, m_cycle.skin(24, 4, {Finish::SEAT}));
            if (!m_isNear) {
                return;
            }
            std::vector<Vec3> piping;
            for (const float along : evenly(0.35f, 7.65f, m_cycle.pieces(28, 8))) {
                piping.push_back(saddle.at(2.0f, along).m_position);
            }
            side.addTube(piping, 0.0026f, m_cycle.pieces(6, 3), {Finish::SEAT}, 0.7f);
        });
    }

    /// The panels between the saddle, the tank and the wings.
    void addSides() {
        const Outline panel{
            {0.105f, 0.830f, 0.02f},
            {-0.060f, 0.808f, 0.05f},
            {-0.200f, 0.786f, 0.05f},
            {-0.340f, 0.780f, 0.05f},
            {-0.500f, 0.790f, 0.04f},
            {-0.660f, 0.806f, 0.02f},
            {-0.560f, 0.750f, 0.03f},
            {-0.440f, 0.690f, 0.04f},
            {-0.330f, 0.610f, 0.03f},
            {-0.225f, 0.620f, 0.04f},
            {-0.080f, 0.720f, 0.05f},
            {0.060f, 0.755f, 0.03f}};
        const Outline cover{
            {-0.030f, 0.756f, 0.02f},
            {-0.230f, 0.650f, 0.04f},
            {-0.345f, 0.625f, 0.02f},
            {-0.330f, 0.490f, 0.03f},
            {-0.250f, 0.470f, 0.04f},
            {-0.170f, 0.560f, 0.05f},
            {-0.040f, 0.650f, 0.04f}};
        const auto out = [](float along, float up) {
            const Curve wide({{-0.66f, 0.140f}, {-0.48f, 0.158f}, {-0.30f, 0.156f}, {-0.10f, 0.128f}, {0.10f, 0.102f}});
            return wide.softAt(along, 0.03f) + 0.012f - 0.30f * std::hypot(up - 0.755f, 0.020f);
        };
        addBothSides(m_body, [&](MeshDraft& side) {
            addPanel(side, m_cycle, panel, {}, m_cycle.cutout({Finish::PAINT}, 0.004f, 0.0025f), out);
            if (m_isFar) {
                return;
            }
            addPanel(side, m_cycle, cover, {}, m_cycle.cutout({Finish::TRIM}, 0.004f, 0.0025f), [](float along, float) {
                return 0.140f + 0.02f * (-0.20f - along);
            });
            if (!m_isNear) {
                return;
            }
            for (const std::array<float, 2>& at :
                 {std::array{0.040f, 0.790f}, std::array{-0.320f, 0.650f}, std::array{-0.560f, 0.774f}}) {
                const Vec3 bolt = m_cycle.at(out(at[0], at[1]) - 0.001f, at[1], at[0]);
                addBolt(side, m_cycle.m_detail, bolt, LEFT, 0.0070f, metal(Metal::BLACK));
                addRod(side, bolt, bolt - LEFT * 0.050f, {0.006f, 0.006f}, 6, {Finish::TRIM});
            }
            addRod(
                side,
                m_cycle.at(0.146f, 0.560f, -0.270f),
                m_cycle.at(0.115f, 0.560f, -0.270f),
                {0.007f, 0.007f},
                6,
                {Finish::TRIM});
        });
    }

    /// The dark face below the bonnet, with the lamps.
    void addFace() {
        const auto place = [&](const Vec2& at) {
            return m_cycle.at(-at.x, at.y, 0.958f - 1.6f * at.x * at.x - 0.30f * (0.66f - at.y));
        };
        const Outline face{
            {-0.080f, 0.672f, 0.02f},
            {-0.240f, 0.650f, 0.02f},
            {-0.225f, 0.560f, 0.03f},
            {-0.120f, 0.530f, 0.03f},
            {0.120f, 0.530f, 0.03f},
            {0.225f, 0.560f, 0.03f},
            {0.240f, 0.650f, 0.02f},
            {0.080f, 0.672f, 0.02f}};
        addCutout(m_body, face, {}, m_cycle.cutout({Finish::TRIM}, 0.006f, 0.003f), place);
        if (m_isNear) {
            const Outline mesh{
                {-0.062f, 0.655f, 0.012f},
                {-0.050f, 0.555f, 0.016f},
                {0.050f, 0.555f, 0.016f},
                {0.062f, 0.655f, 0.012f}};
            CutoutMesh grille = m_cycle.cutout({Finish::GRILLE, FINE_NET}, 0.0f, 0.0f);
            grille.m_hasBack = false;
            addCutout(m_body, mesh, {}, grille, [&](const Vec2& at) { return place(at) + Vec3{0.0f, 0.0f, 0.0020f}; });
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            const Quat turn = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.24f) * lookingAhead();
            addLampPod(
                side, m_plan.m_headLamp, turn, {0.074f, 0.040f, 0.056f}, m_cycle, headLampOf(m_cycle), {Finish::TRIM});
        });
    }

    void addTail() {
        const std::vector<SkinLine> lines{
            {{{0.0f, 0.772f, -1.000f},
              {0.0f, 0.806f, -0.960f},
              {0.0f, 0.822f, -0.880f},
              {0.0f, 0.826f, -0.780f},
              {0.0f, 0.812f, -0.700f}}},
            {{{0.066f, 0.772f, -0.994f},
              {0.080f, 0.804f, -0.955f},
              {0.090f, 0.820f, -0.880f},
              {0.096f, 0.823f, -0.780f},
              {0.098f, 0.810f, -0.700f}},
             true},
            {{{0.102f, 0.754f, -0.984f},
              {0.120f, 0.778f, -0.950f},
              {0.136f, 0.790f, -0.880f},
              {0.146f, 0.794f, -0.780f},
              {0.150f, 0.786f, -0.700f}}}};
        addBothSides(m_body, [&](MeshDraft& side) {
            skinOf(lines).addTo(side, m_cycle.skin(10, 2, {Finish::PAINT}, 0.004f));
            addLampPod(
                side, m_plan.m_tailLamp, {}, {0.044f, 0.020f, 0.048f}, m_cycle, tailLampOf(m_cycle), {Finish::TRIM});
            if (!m_isFar) {
                side.addTube(
                    line(
                        {{0.088f, 0.700f, -0.800f},
                         {0.150f, 0.704f, -0.930f},
                         {0.140f, 0.715f, -1.026f},
                         {0.060f, 0.722f, -1.050f},
                         {0.0f, 0.722f, -1.052f}}),
                    0.0105f,
                    m_cycle.pieces(10, 3),
                    metal(Metal::ALUMINIUM));
            }
        });
        if (m_isFar) {
            return;
        }
        m_body.addBox(
            m_cycle.at(0.0f, 0.728f, -0.880f), {0.100f, 0.028f, 0.095f}, 0.014f, m_cycle.pieces(3, 0), {Finish::TRIM});
    }

    void addFrame() {
        if (!m_cycle.m_detail.m_hasRods) {
            return;
        }
        const std::size_t sides = m_cycle.pieces(12, 3);
        const Dress alloy = metal(Metal::ALUMINIUM);
        addBothSides(m_body, [&](MeshDraft& side) {
            side.addTube(
                line(
                    {{0.040f, 0.860f, 0.330f},
                     {0.100f, 0.800f, 0.180f},
                     {0.130f, 0.720f, -0.040f},
                     {0.136f, 0.640f, -0.200f},
                     {0.136f, 0.480f, -0.285f},
                     {0.134f, 0.365f, -0.270f},
                     {0.132f, 0.325f, -0.170f},
                     {0.132f, 0.322f, 0.150f},
                     {0.128f, 0.330f, 0.420f},
                     {0.118f, 0.380f, 0.620f},
                     {0.106f, 0.520f, 0.760f},
                     {0.092f, 0.640f, 0.800f},
                     {0.076f, 0.700f, 0.720f},
                     {0.050f, 0.810f, 0.420f}}),
                TUBE_RADIUS,
                sides,
                alloy);
            side.addTube(
                line(
                    {{0.108f, 0.728f, -0.040f},
                     {0.100f, 0.748f, -0.320f},
                     {0.094f, 0.752f, -0.620f},
                     {0.086f, 0.735f, -0.900f}}),
                0.0125f,
                sides,
                alloy);
            side.addTube(
                line({{0.136f, 0.460f, -0.284f}, {0.118f, 0.600f, -0.520f}, {0.096f, 0.742f, -0.720f}}),
                0.0125f,
                sides,
                alloy);
            side.addTube(
                line(
                    {{0.134f, 0.360f, -0.268f},
                     {0.120f, 0.345f, -0.480f},
                     {0.110f, 0.370f, -0.700f},
                     {0.104f, 0.480f, -0.760f},
                     {0.100f, 0.740f, -0.740f}}),
                0.0125f,
                sides,
                alloy);
        });
        const auto addTie = [&](const Vec3& end) {
            const Vec3 at = m_cycle.at(end.x, end.y, end.z);
            addRod(m_body, mirrored(at), at, {0.0115f, 0.0115f}, sides, alloy);
        };
        addTie({0.128f, 0.330f, 0.420f});
        addTie({0.094f, 0.635f, 0.800f});
        addTie({0.134f, 0.362f, -0.268f});
        addTie({0.110f, 0.370f, -0.700f});
        for (const bool isFront : {true, false}) {
            const Axle& axle = isFront ? m_cycle.m_frame.frontAxle() : m_cycle.m_frame.lastAxle();
            const Vec3 hinge = isFront ? m_cycle.m_frame.m_cycle.m_frontHinge : m_cycle.m_frame.m_cycle.m_rearHinge;
            addGearbox({0.0f, hinge.y, axle.m_along}, isFront ? -1.0f : 1.0f);
            addBothSides(m_body, [&](MeshDraft& side) {
                for (const float along : {-0.115f, 0.115f}) {
                    addRod(
                        side,
                        {hinge.x, hinge.y - 0.075f, axle.m_along + along},
                        {hinge.x, hinge.y + 0.085f, axle.m_along + along},
                        {0.0125f, 0.0125f},
                        sides,
                        alloy);
                }
                for (const float up : {-0.055f, 0.060f}) {
                    addRod(
                        side,
                        {hinge.x, hinge.y + up, axle.m_along - 0.125f},
                        {hinge.x, hinge.y + up, axle.m_along + 0.125f},
                        {0.0110f, 0.0110f},
                        sides,
                        alloy);
                }
                const Vec3 mount = damperTop(isFront);
                addRod(side, mount + LEFT * 0.022f, {0.0f, mount.y, mount.z}, {0.0115f, 0.0115f}, sides, alloy);
                addRod(
                    side,
                    {0.085f, hinge.y + 0.050f, axle.m_along},
                    {0.085f, mount.y, mount.z},
                    {0.0125f, 0.0125f},
                    sides,
                    alloy);
            });
        }
        const std::array pan{
            PodCut{{0.0f, 0.312f, -0.620f}, 0.090f, 0.006f, 0.006f, 4.0f},
            PodCut{{0.0f, 0.302f, -0.200f}, 0.128f, 0.006f, 0.006f, 4.0f},
            PodCut{{0.0f, 0.302f, 0.300f}, 0.128f, 0.006f, 0.006f, 4.0f},
            PodCut{{0.0f, 0.345f, 0.600f}, 0.112f, 0.006f, 0.006f, 4.0f},
            PodCut{{0.0f, 0.480f, 0.765f}, 0.098f, 0.006f, 0.006f, 4.0f}};
        m_cycle.body(pan, 0.004f).addTo(m_body, m_cycle.pod(10, 12, alloy));
    }

    /// The gears between the wheels of an axle, whose shaft from the engine arrives from `ahead`.
    void addGearbox(const Vec3& middle, float ahead) {
        if (m_isFar) {
            m_body.addBox(middle, {0.080f, 0.055f, 0.060f}, 0.0f, 0, metal(Metal::ALUMINIUM));
            return;
        }
        const Dress alloy = metal(Metal::ALUMINIUM);
        const std::array half{
            LathePoint{0.074f, 0.0f},
            LathePoint{0.074f, 0.010f},
            LathePoint{0.068f, 0.010f},
            LathePoint{0.066f, 0.030f},
            LathePoint{0.052f, 0.052f},
            LathePoint{0.040f, 0.060f},
            LathePoint{0.036f, 0.086f},
            LathePoint{0.0f, 0.086f}};
        addBothSides(m_body, [&](MeshDraft& side) {
            side.addLathe(middle, LEFT, half, m_cycle.pieces(24, 8), alloy);
            if (!m_isNear) {
                return;
            }
            for (std::size_t bolt = 0; bolt < 6; ++bolt) {
                const float angle = (static_cast<float>(bolt) + 0.5f) * TURN / 6.0f;
                const Vec3 at{0.009f, 0.0705f * std::cos(angle), 0.0705f * std::sin(angle)};
                addBolt(side, m_cycle.m_detail, middle + at, LEFT, 0.0045f);
            }
        });
        const Vec3 way{0.0f, 0.0f, ahead};
        const std::array neck{
            LathePoint{0.046f, 0.040f},
            LathePoint{0.040f, 0.080f},
            LathePoint{0.030f, 0.104f},
            LathePoint{0.034f, 0.108f},
            LathePoint{0.034f, 0.118f},
            LathePoint{0.0f, 0.120f}};
        m_body.addLathe(middle, way, neck, m_cycle.pieces(16, 6), alloy);
        addRod(
            m_body,
            middle + way * 0.110f,
            m_cycle.at(0.0f, 0.400f, 0.0f) + way * -0.150f,
            {0.0150f, 0.0150f},
            m_cycle.pieces(12, 4),
            metal(Metal::STEEL));
    }

    void addEngine() {
        addMotor(
            m_cycle,
            {.m_middle = {0.0f, 0.440f, 0.010f},
             .m_half = {0.112f, 0.118f, 0.200f},
             .m_head = {0.0f, 0.735f, 0.110f},
             .m_halfWide = 0.074f,
             .m_halfDeep = 0.082f,
             .m_fins = 7,
             .m_cover = metal(Metal::ALUMINIUM)});
        addExhausts(
            m_body,
            m_cycle,
            m_plan,
            1.0f,
            {{-0.020f, 0.684f, 0.140f},
             {-0.046f, 0.664f, 0.262f},
             {-0.108f, 0.600f, 0.268f},
             {-0.150f, 0.560f, 0.170f},
             {-0.158f, 0.560f, 0.0f},
             {-0.152f, 0.580f, -0.240f}});
        addHangers();
        if (!m_isNear) {
            return;
        }
        addRadiator(
            m_body,
            m_cycle,
            m_cycle.at(0.0f, 0.610f, 0.545f),
            {0.110f, 0.105f, 0.016f},
            Quat::fromAxisAngle(LEFT, -0.12f));
        addBothSides(m_body, [&](MeshDraft& side) {
            addRod(
                side,
                m_cycle.at(0.085f, 0.690f, 0.540f),
                m_cycle.at(0.074f, 0.715f, 0.690f),
                {0.007f, 0.007f},
                8,
                {Finish::STEEL});
            addCable(
                side,
                m_cycle.m_detail,
                {m_cycle.at(0.080f, 0.540f, 0.540f),
                 m_cycle.at(0.086f, 0.560f, 0.400f),
                 m_cycle.at(0.052f, 0.620f, 0.180f)},
                0.012f,
                {Finish::RUBBER});
        });
        const std::array box{
            PodCut{{0.0f, 0.690f, -0.500f}, 0.075f, 0.040f, 0.090f, 4.0f},
            PodCut{{0.0f, 0.690f, -0.360f}, 0.095f, 0.060f, 0.110f, 4.0f},
            PodCut{{0.0f, 0.680f, -0.200f}, 0.080f, 0.055f, 0.070f, 4.0f}};
        m_cycle.body(box, 0.010f).addTo(m_body, m_cycle.pod(4, 14, {Finish::TRIM}));
        addRod(
            m_body,
            m_cycle.at(0.0f, 0.660f, -0.210f),
            m_cycle.at(0.0f, 0.655f, 0.050f),
            {0.032f, 0.028f},
            m_cycle.pieces(14, 5),
            {Finish::RUBBER});
    }

    /// What the silencers hang from.
    void addHangers() {
        const Vec3 foot = lerp(m_plan.m_silencer, m_plan.m_silencerEnd, 0.42f);
        const float high = onWing({0.170f, 0.794f, -0.700f}, false).y;
        const Vec3 middle{foot.x, 0.5f * (foot.y + high), foot.z};
        for (std::size_t index = 0; index < m_plan.m_silencers; ++index) {
            const Vec3 place = index == 0 ? middle : mirrored(middle);
            m_body.addBox(place, {0.0045f, 0.5f * (high - foot.y), 0.0180f}, 0.0f, 0, metal(Metal::BLACK));
        }
    }

    /// The bars between the wheels with the floors for the feet in them, and what keeps the legs from the tyres.
    void addFootrests() {
        const float out = m_cycle.m_frame.frontAxle().m_across + 0.020f;
        const float wide = m_cycle.at(0.132f, 0.0f, 0.0f).x;
        const auto place = [&](float share, float up, float along) {
            const Vec3 at = m_cycle.at(0.0f, up, along);
            return Vec3{std::lerp(wide, out, share), at.y, at.z};
        };
        const Vec3& peg = m_cycle.m_frame.m_cycle.m_peg;
        addBothSides(m_body, [&](MeshDraft& side) {
            const std::array bar{
                place(0.0f, 0.330f, 0.225f),
                place(0.45f, 0.336f, 0.222f),
                place(0.86f, 0.345f, 0.196f),
                place(1.0f, 0.350f, 0.120f),
                place(1.0f, 0.350f, -0.120f),
                place(0.86f, 0.345f, -0.205f),
                place(0.45f, 0.338f, -0.240f),
                place(0.0f, 0.334f, -0.245f)};
            side.addTube(
                smoothLine(bar, m_cycle.pieces(4, 1)), TUBE_RADIUS, m_cycle.pieces(12, 3), metal(Metal::ALUMINIUM));
            const Outline floor{
                {-0.236f, 0.02f, 0.01f},
                {-0.226f, 0.60f, 0.02f},
                {-0.150f, 0.96f, 0.02f},
                {0.150f, 0.96f, 0.02f},
                {0.214f, 0.60f, 0.02f},
                {0.218f, 0.02f, 0.01f}};
            std::vector<Outline> slots;
            if (m_isNear) {
                for (const float along : {-0.140f, -0.070f, 0.0f, 0.070f, 0.140f}) {
                    for (const float share : {0.24f, 0.62f}) {
                        slots.push_back(
                            {{along - 0.022f, share - 0.13f, 0.010f},
                             {along - 0.022f, share + 0.13f, 0.010f},
                             {along + 0.022f, share + 0.13f, 0.010f},
                             {along + 0.022f, share - 0.13f, 0.010f}});
                    }
                }
            }
            addCutout(side, floor, slots, m_cycle.cutout({Finish::TRIM}, 0.008f, 0.0f), [&](const Vec2& at) {
                return place(at.y, 0.338f + 0.012f * at.y, at.x);
            });
            if (m_isNear) {
                for (const float along : {-0.030f, 0.030f}) {
                    side.addBox(
                        {peg.x, place(0.0f, 0.352f, 0.0f).y, peg.z + along},
                        {0.075f, 0.012f, 0.008f},
                        0.002f,
                        1,
                        metal(Metal::STEEL));
                }
            }
            for (const bool isFront : {true, false}) {
                const ShellMesh mesh{
                    .m_columns = m_cycle.pieces(8, 2),
                    .m_rows = m_cycle.pieces(8, 2),
                    .m_thickness = 0.004f,
                    .m_outside = {Finish::TRIM},
                    .m_inside = {Finish::TRIM}};
                addShell(side, mesh, [&](float across, float down) {
                    const float inner = isFront ? across : 1.0f - across;
                    const Vec3 top = isFront ? onWing({std::lerp(0.155f, 0.300f, inner), 0.520f, 0.268f}, true)
                                             : onWing({std::lerp(0.155f, 0.300f, inner), 0.470f, -0.304f}, false);
                    const Vec3 foot = place(std::lerp(0.03f, 0.62f, inner), 0.334f, isFront ? 0.214f : -0.232f);
                    return lerp(top, foot, down);
                });
            }
        });
    }

    /// Where the damper of an axle is held at its upper end.
    [[nodiscard]] Vec3 damperTop(bool isFront) const {
        const Axle& axle = isFront ? m_cycle.m_frame.frontAxle() : m_cycle.m_frame.lastAxle();
        const Vec3 usual = m_cycle.at(0.150f, 0.655f, 0.0f);
        return {usual.x, usual.y, axle.m_along + 0.030f};
    }

    /// The arms that carry the wheels, with their dampers and half shafts.
    void addArms() {
        if (m_isFar) {
            for (const Axle& axle : {m_cycle.m_frame.frontAxle(), m_cycle.m_frame.lastAxle()}) {
                const Vec3 middle{0.0f, axle.m_wheelRadius, axle.m_along};
                const float half = axle.m_across + 0.49f * axle.m_tyreWidth;
                m_body.addBox(middle, {half, 0.024f, 0.030f}, 0.0f, 0, {Finish::STEEL});
            }
            const Vec3 middle = lerp(m_cycle.m_frame.wheelMiddle(0, true), m_cycle.m_frame.wheelMiddle(1, true), 0.5f);
            const float reach = 0.5f * (m_cycle.m_frame.frontAxle().m_along - m_cycle.m_frame.lastAxle().m_along);
            const float high = m_cycle.at(0.0f, 0.400f, 0.0f).y;
            const Vec3 half{0.060f, 0.5f * (high - middle.y), reach};
            m_body.addBox({0.0f, 0.5f * (high + middle.y), middle.z}, half, 0.0f, 0, {Finish::STEEL});
        }
        if (!m_cycle.m_detail.m_hasRods) {
            return;
        }
        for (const bool isFront : {true, false}) {
            const VehicleFrame& frame = m_cycle.m_frame;
            const Axle& axle = isFront ? frame.frontAxle() : frame.lastAxle();
            const Vec3 middle{axle.m_across, axle.m_wheelRadius, axle.m_along};
            const Vec3 hinge = isFront ? frame.m_cycle.m_frontHinge : frame.m_cycle.m_rearHinge;
            MeshDraft& hub = isFront ? m_cycle.m_frontHub : m_cycle.m_rearHub;
            const float knuckle = middle.x - 0.5f * axle.m_tyreWidth + 0.020f;
            const std::size_t sides = m_cycle.pieces(8, 3);
            for (const float up : {-0.055f, 0.060f}) {
                const Vec3 joint{knuckle, middle.y + 1.15f * up, middle.z};
                for (const float along : {-0.115f, 0.115f}) {
                    addRod(
                        hub,
                        {hinge.x, hinge.y + up, middle.z + along},
                        joint,
                        {0.0135f, 0.0125f},
                        sides,
                        metal(Metal::ALUMINIUM));
                }
            }
            hub.addBox(
                {knuckle, middle.y, middle.z}, {0.022f, 0.085f, 0.036f}, 0.012f, m_cycle.pieces(2, 0), {Finish::STEEL});
            const Vec3 gear{0.080f, hinge.y, middle.z};
            addRod(hub, gear, middle, {0.0130f, 0.0130f}, sides, metal(Metal::STEEL));
            if (!m_cycle.m_detail.m_isFar) {
                const Vec3 way = normalize(middle - gear);
                const std::array boot{
                    LathePoint{0.034f, 0.0f},
                    LathePoint{0.034f, 0.012f},
                    LathePoint{0.027f, 0.020f},
                    LathePoint{0.029f, 0.026f},
                    LathePoint{0.022f, 0.034f},
                    LathePoint{0.024f, 0.040f},
                    LathePoint{0.016f, 0.050f}};
                hub.addLathe(gear, way, boot, m_cycle.pieces(16, 6), {Finish::RUBBER});
                hub.addLathe(
                    gear + way * ((knuckle - 0.018f - gear.x) / way.x),
                    way * -1.0f,
                    boot,
                    m_cycle.pieces(16, 6),
                    {Finish::RUBBER});
            }
            if (!m_cycle.m_detail.m_isFar) {
                const Vec3 lower{std::lerp(hinge.x, knuckle, 0.62f), middle.y + 0.045f, middle.z + 0.030f};
                addDamper(hub, damperTop(isFront), lower, m_cycle);
                const std::array disc{LathePoint{0.085f, 0.004f}, LathePoint{0.085f, 0.009f}, LathePoint{0.0f, 0.009f}};
                hub.addLathe(
                    {knuckle + 0.024f, middle.y, middle.z},
                    {1.0f, 0.0f, 0.0f},
                    disc,
                    m_cycle.pieces(24, 8),
                    metal(Metal::DRILLED));
                addCaliper(
                    hub,
                    middle,
                    {.m_across = knuckle + 0.028f - middle.x, .m_radius = 0.085f, .m_angle = -1.2f, .m_mount = middle},
                    m_cycle);
            }
        }
    }

    /// The bar in front of the nose.
    void addBar() {
        if (m_cycle.m_recipe.m_frontBumper == Bumper::PAINTED) {
            return;
        }
        MeshDraft& bar = m_cycle[Part::BUMPER_FRONT];
        const std::size_t sides = m_cycle.pieces(12, 3);
        const Dress dress =
            m_cycle.m_recipe.m_frontBumper == Bumper::BRIGHT ? Dress{Finish::BRIGHT} : metal(Metal::BLACK);
        addBothSides(bar, [&](MeshDraft& side) {
            side.addTube(
                line(
                    {{0.103f, 0.550f, 0.772f},
                     {0.112f, 0.542f, 0.920f},
                     {0.122f, 0.522f, 1.020f},
                     {0.126f, 0.462f, 1.052f},
                     {0.116f, 0.402f, 1.030f},
                     {0.108f, 0.374f, 0.940f},
                     {0.114f, 0.400f, 0.660f}}),
                TUBE_RADIUS,
                sides,
                dress);
            if (!m_isFar) {
                side.addTube(
                    line(
                        {{0.120f, 0.500f, 1.040f},
                         {0.185f, 0.496f, 1.020f},
                         {0.240f, 0.488f, 0.965f},
                         {0.225f, 0.496f, 0.900f},
                         {0.104f, 0.520f, 0.762f}}),
                    0.0110f,
                    sides,
                    dress);
            }
        });
        for (const Vec3& end : {Vec3{0.122f, 0.522f, 1.020f}, Vec3{0.116f, 0.402f, 1.030f}}) {
            const Vec3 at = m_cycle.at(end.x, end.y, end.z);
            addRod(bar, mirrored(at), at, {0.0115f, 0.0115f}, sides, dress);
        }
        if (!m_isNear) {
            return;
        }
        const Outline plate{
            {-0.112f, 0.404f, 0.02f}, {-0.118f, 0.518f, 0.02f}, {0.118f, 0.518f, 0.02f}, {0.112f, 0.404f, 0.02f}};
        CutoutMesh mesh = m_cycle.cutout({Finish::GRILLE, FINE_NET}, 0.004f, 0.0f);
        addCutout(bar, plate, {}, mesh, [&](const Vec2& at) {
            return m_cycle.at(-at.x, at.y, 1.046f - 5.0f * (at.y - 0.462f) * (at.y - 0.462f));
        });
    }

    void addRacks() {
        const Luggage kind = m_cycle.m_recipe.m_luggage;
        if (kind == Luggage::NONE || kind == Luggage::BASKET || !m_cycle.m_detail.m_hasRods) {
            return;
        }
        addRack(
            0.250f,
            m_cycle.at(0.0f, 0.885f, 0.450f),
            m_cycle.at(0.0f, 0.850f, 0.860f),
            {onWing({0.215f, 0.770f, 0.530f}, true), onWing({0.205f, 0.720f, 0.790f}, true)});
        const Vec3 front = m_cycle.at(0.0f, 0.885f, -0.780f);
        const Vec3 rear = m_cycle.at(0.0f, 0.885f, -1.060f);
        addRack(
            0.320f, front, rear, {onWing({0.270f, 0.790f, -0.810f}, false), onWing({0.230f, 0.780f, -0.940f}, false)});
        if (kind == Luggage::RACK) {
            return;
        }
        const Vec3 half{kind == Luggage::BOX ? 0.300f : 0.120f, 0.130f, 0.150f};
        const auto addTrunk = [&](MeshDraft& draft, float across) {
            const Vec3 middle = lerp(front, rear, 0.55f) + Vec3{across, half.y + 0.006f, 0.0f};
            addCase(draft, middle, half, m_cycle, {Finish::TRIM}, {Finish::TRIM});
        };
        if (kind == Luggage::BOX) {
            addTrunk(m_body, 0.0f);
        } else {
            addBothSides(m_body, [&](MeshDraft& side) { addTrunk(side, 0.190f); });
        }
    }

    /// A rack from `from` to `to`, which stands on `feet` at each side.
    void addRack(float half, const Vec3& from, const Vec3& to, const std::array<Vec3, 2>& feet) {
        const std::size_t sides = m_cycle.pieces(10, 3);
        const Dress dress = metal(Metal::BLACK);
        addBothSides(m_body, [&](MeshDraft& side) {
            const std::array edge{
                Vec3{0.0f, from.y, from.z},
                Vec3{0.80f * half, from.y, from.z},
                Vec3{half, lerp(from, to, 0.18f).y, lerp(from, to, 0.18f).z},
                Vec3{half, lerp(from, to, 0.82f).y, lerp(from, to, 0.82f).z},
                Vec3{0.80f * half, to.y, to.z},
                Vec3{0.0f, to.y, to.z}};
            side.addTube(smoothLine(edge, m_cycle.pieces(3, 1)), 0.0105f, sides, dress);
            for (const float share : {0.33f, 0.66f}) {
                addRod(
                    side, {share * half, from.y, from.z}, {share * half, to.y, to.z}, {0.0075f, 0.0075f}, sides, dress);
            }
            const std::array tops{
                lerp(from, to, 0.22f) + LEFT * (0.99f * half), lerp(from, to, 0.78f) + LEFT * (0.99f * half)};
            for (std::size_t leg = 0; leg < feet.size(); ++leg) {
                const Vec3 foot = feet[leg] - Vec3{0.0f, 0.012f, 0.0f};
                addRod(side, tops[leg], foot, {0.0085f, 0.0085f}, sides, dress);
            }
        });
        addRod(m_body, {0.0f, from.y, from.z}, {0.0f, to.y, to.z}, {0.0075f, 0.0075f}, sides, dress);
        for (const float share : {0.36f, 0.68f}) {
            const Vec3 end = lerp(from, to, share) + LEFT * (0.985f * half);
            addRod(m_body, mirrored(end), end, {0.0065f, 0.0065f}, sides, dress);
        }
    }

    /// The instruments and the column of the handlebars.
    void addCowl() {
        MeshDraft& steered = m_cycle[Part::STEERING_WHEEL];
        const std::size_t sides = m_cycle.pieces(12, 3);
        addRod(
            steered,
            m_cycle.onHead(0.0f, -0.18f, 0.0f),
            m_cycle.onHead(0.0f, 0.055f, 0.0f),
            {0.018f, 0.018f},
            sides,
            {Finish::TRIM});
        const std::array column{
            PodCut{m_cycle.onHead(0.0f, -0.190f, -0.010f), 0.088f, 0.070f, 0.080f, 2.8f},
            PodCut{m_cycle.onHead(0.0f, -0.110f, 0.0f), 0.068f, 0.056f, 0.060f, 2.8f},
            PodCut{m_cycle.onHead(0.0f, -0.030f, 0.0f), 0.050f, 0.044f, 0.044f, 2.6f}};
        Pod(column, 0.010f).addTo(m_body, m_cycle.pod(6, 18, {Finish::TRIM}));
        const std::array cowl{
            PodCut{{0.0f, 1.030f, 0.210f}, 0.050f, 0.026f, 0.026f, 2.8f},
            PodCut{{0.0f, 1.035f, 0.270f}, 0.078f, 0.040f, 0.040f, 2.8f},
            PodCut{{0.0f, 1.020f, 0.340f}, 0.066f, 0.034f, 0.040f, 2.6f},
            PodCut{{0.0f, 0.995f, 0.385f}, 0.036f, 0.018f, 0.024f, 2.4f}};
        m_cycle.head(cowl, 0.008f).addTo(steered, m_cycle.pod(8, 20, {Finish::TRIM}));
        if (m_cycle.m_detail.m_hasMarks) {
            const Quat lean = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.75f);
            const Vec3 dash = m_cycle.m_space.onHead({0.0f, 1.072f, 0.225f});
            steered.addBox(dash, {0.054f, 0.036f, 0.010f}, 0.008f, 2, {Finish::TRIM}, lean);
            addPane(steered, {dash - rotate(lean, {0.0f, 0.0f, 0.0105f}), lean}, 0.044f, 0.027f, {Finish::SCREEN});
        }
    }

    CycleDraft& m_cycle;
    const CyclePlan& m_plan;
    MeshDraft& m_body;
    bool m_isNear = true;
    bool m_isFar = false;
};

}  // namespace

void addQuadBike(CycleDraft& cycle, const CyclePlan& plan) {
    QuadBike(cycle, plan).build();
}

}  // namespace MakersDozen::Vehicles
