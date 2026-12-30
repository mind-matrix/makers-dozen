#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "CycleBodies.h"
#include "CycleChassis.h"
#include "CycleWheels.h"
#include "Loft.h"
#include "MakersDozen/Vehicles/Curve.h"
#include "Moulding.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float QUARTER = 0.5f * std::numbers::pi_v<float>;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr float DISC_RADIUS = 0.160f;
constexpr float REAR_DISC_RADIUS = 0.110f;
/// Where the sides of the fairing start to bend towards its nose.
constexpr float BEND = 0.40f;
/// How far behind the bend the sides are drawn in by `DRAWN_IN`.
constexpr float TAPER = 0.76f;
constexpr float DRAWN_IN = 0.35f;
/// How far the bends of its panels are spread out.
constexpr float SOFTNESS = 0.055f;

/// The shape that the panels, the lamps and the screen at the front of a racing motorcycle lie on. A place on it is how
/// far around it from its nose, towards the left where that is negative, and how high.
class Fairing final {
public:
    [[nodiscard]] Vec3 at(const Vec2& place, float proud) const {
        const float size = m_nose.softAt(place.y, SOFTNESS) - BEND;
        const float away = std::abs(place.x);
        const float side = place.x > 0.0f ? -1.0f : 1.0f;
        const float wide = m_wide.softAt(place.y, SOFTNESS) + proud;
        if (away < size * QUARTER) {
            const float angle = away / size;
            return {side * wide * std::sin(angle), place.y, BEND + (size + proud) * std::cos(angle)};
        }
        const float behind = away - size * QUARTER;
        const float narrow = 1.0f - DRAWN_IN * std::pow(behind / TAPER, 2.2f);
        return {side * wide * narrow, place.y, BEND - behind};
    }

    /// The place at the left side that is `along` the motorcycle.
    [[nodiscard]] Corner beside(float along, float up, float round = 0.03f) const {
        const float size = m_nose.softAt(up, SOFTNESS) - BEND;
        const float ahead = std::clamp((along - BEND) / size, 0.0f, 1.0f);
        const float away = along > BEND ? size * std::acos(ahead) : size * QUARTER + BEND - along;
        return {-away, up, round};
    }

    /// The place `across` to the left of its nose, seen from ahead.
    [[nodiscard]] Corner facing(float across, float up, float round = 0.03f) const {
        const float size = m_nose.softAt(up, SOFTNESS) - BEND;
        return {-size * std::asin(std::clamp(across / m_wide.softAt(up, SOFTNESS), -1.0f, 1.0f)), up, round};
    }

private:
    Curve m_nose{
        {0.15f, 0.430f},
        {0.35f, 0.475f},
        {0.55f, 0.590f},
        {0.67f, 0.735f},
        {0.75f, 0.788f},
        {0.83f, 0.782f},
        {0.90f, 0.740f},
        {0.97f, 0.655f},
        {1.09f, 0.480f},
        {1.20f, 0.440f}};
    Curve m_wide{
        {0.13f, 0.070f},
        {0.20f, 0.135f},
        {0.29f, 0.182f},
        {0.42f, 0.214f},
        {0.60f, 0.236f},
        {0.72f, 0.240f},
        {0.80f, 0.226f},
        {0.88f, 0.190f},
        {0.97f, 0.150f},
        {1.10f, 0.108f}};
};

/// `outline` followed by its mirror image, back to where it starts.
Outline bothSides(Outline outline) {
    for (std::size_t corner = outline.size(); corner-- > 0;) {
        const Corner& left = outline[corner];
        if (left.m_along < -1.0e-5f) {
            outline.push_back({-left.m_along, left.m_up, left.m_round});
        }
    }
    return outline;
}

/// Puts the bodywork of a racing motorcycle around its engine.
class RacingBike final {
public:
    RacingBike(CycleDraft& cycle, const CyclePlan& plan) :
            m_cycle(cycle),
            m_plan(plan),
            m_body(cycle[Part::BODY]),
            m_isNear(cycle.m_detail.m_hasMarks),
            m_isFar(cycle.m_detail.m_isFar) {
    }

    void build() {
        addFairing();
        addScreen();
        addCockpit();
        addTank();
        addSaddle();
        addTail();
        addFrame();
        addEngine();
        addFront();
        addRear();
        const bool isLow = m_cycle.m_recipe.m_handlebars == Handlebars::LOW;
        addHandlebars(m_cycle, isLow ? m_cycle.onHead(0.108f, -0.055f, 0.028f) : m_cycle.onHead(0.0f, 0.052f, 0.010f));
        addMirrors(m_cycle, m_plan, MirrorKind::WING, metal(Metal::BLACK), metal(Metal::BLACK));
        addPlateHolder(m_cycle, m_plan.m_plateFoot, m_plan.m_plate);
        addLuggage(
            m_cycle,
            m_cycle.at(0.0f, 0.960f, -0.560f),
            m_cycle.at(0.0f, 1.030f, -0.840f),
            m_cycle.at(0.053f, 0.970f, -0.710f),
            0.075f);
    }

private:
    void addOnFairing(
        MeshDraft& draft,
        const Outline& outline,
        std::span<const Outline> holes,
        const CutoutMesh& mesh,
        float proud) const {
        addCutout(draft, outline, holes, mesh, [&](const Vec2& place) {
            const Vec3 point = m_fairing.at(place, proud);
            return m_cycle.at(point.x, point.y, point.z);
        });
    }

    void addFairing() {
        const Fairing& on = m_fairing;
        const Outline cowl = bothSides(
            {{0.0f, 0.900f, 0.02f},
             on.beside(0.722f, 0.892f, 0.02f),
             on.beside(0.700f, 0.866f),
             on.beside(0.648f, 0.838f),
             on.beside(0.508f, 0.822f, 0.05f),
             on.beside(0.348f, 0.793f, 0.05f),
             on.beside(0.218f, 0.764f, 0.05f),
             on.beside(0.020f, 0.664f, 0.012f),
             on.beside(0.132f, 0.636f, 0.02f),
             on.beside(0.186f, 0.616f),
             on.beside(0.148f, 0.562f),
             on.beside(0.103f, 0.466f, 0.04f),
             on.beside(0.025f, 0.380f, 0.04f),
             on.beside(-0.103f, 0.297f),
             on.beside(-0.155f, 0.226f, 0.008f),
             on.beside(-0.030f, 0.269f),
             on.beside(0.059f, 0.374f, 0.04f),
             on.beside(0.223f, 0.470f, 0.04f),
             on.beside(0.345f, 0.533f, 0.05f),
             on.beside(0.487f, 0.606f, 0.05f),
             on.facing(0.150f, 0.662f, 0.05f),
             on.facing(0.050f, 0.695f)});
        const Outline scoop{
            on.beside(0.183f, 0.665f, 0.01f),
            on.beside(0.244f, 0.706f),
            on.beside(0.326f, 0.742f),
            on.beside(0.395f, 0.752f),
            on.beside(0.499f, 0.736f, 0.01f),
            on.beside(0.463f, 0.703f),
            on.beside(0.332f, 0.672f),
            on.beside(0.211f, 0.636f, 0.01f)};
        const Outline lamp{
            on.facing(0.050f, 0.744f, 0.010f),
            on.facing(0.050f, 0.778f, 0.012f),
            on.facing(0.105f, 0.808f, 0.04f),
            on.facing(0.164f, 0.820f, 0.012f),
            on.facing(0.170f, 0.802f, 0.012f),
            on.facing(0.142f, 0.768f, 0.04f),
            on.facing(0.088f, 0.744f, 0.03f)};
        const Outline intake = bothSides(
            {{0.0f, 0.782f, 0.01f},
             on.facing(0.030f, 0.780f, 0.010f),
             on.facing(0.034f, 0.742f, 0.012f),
             on.facing(0.024f, 0.718f, 0.010f),
             {0.0f, 0.715f, 0.01f}});
        std::vector<Outline> holes;
        if (m_cycle.m_detail.m_hasRods) {
            holes = {scoop, flipped(scoop)};
        }
        if (m_isNear) {
            holes.insert(holes.end(), {lamp, flipped(lamp), intake});
        }
        CutoutMesh paint = m_cycle.cutout({Finish::PAINT}, 0.006f, 0.0032f);
        paint.m_cell *= 0.8f;
        addOnFairing(m_body, cowl, holes, paint, 0.0f);

        CutoutMesh glass = m_cycle.cutout(headLampOf(m_cycle), 0.0f, 0.0f);
        glass.m_isLamp = true;
        glass.m_hasBack = false;
        addBothSides(m_body, [&](MeshDraft& side) {
            addOnFairing(side, m_isNear ? widened(lamp) : lamp, {}, glass, m_isNear ? -0.0045f : 0.002f);
        });
        if (m_isNear) {
            const std::array opening{intake};
            const CutoutMesh duct = m_cycle.cutout({Finish::TRIM}, 0.013f, 0.0f);
            addOnFairing(m_body, widened(intake), opening, duct, -0.0045f);
            addOnFairing(
                m_body, widened(intake), {}, m_cycle.cutout({Finish::GRILLE, FINE_NET}, 0.002f, 0.0f), -0.0155f);
            addOnFairing(m_body, widened(intake), {}, m_cycle.cutout({Finish::TRIM}, 0.004f, 0.0f), -0.0170f);
        } else {
            addOnFairing(m_body, intake, {}, m_cycle.cutout({Finish::TRIM}, 0.0f, 0.0f), 0.002f);
        }
        addLowerPanels(paint);
        addStays();
    }

    /// `outline` at the other side.
    [[nodiscard]] static Outline flipped(Outline outline) {
        for (Corner& corner : outline) {
            corner.m_along = -corner.m_along;
        }
        return outline;
    }

    /// `outline`, drawn a little larger around its middle, for what lies behind an opening.
    [[nodiscard]] static Outline widened(Outline outline) {
        Vec2 middle;
        for (const Corner& corner : outline) {
            middle += Vec2{corner.m_along, corner.m_up} * (1.0f / static_cast<float>(outline.size()));
        }
        for (Corner& corner : outline) {
            corner.m_along = middle.x + (corner.m_along - middle.x) * 1.12f;
            corner.m_up = middle.y + (corner.m_up - middle.y) * 1.16f;
        }
        return outline;
    }

    /// The panels beneath the cowl, around the foot of the engine, and the pan between them.
    void addLowerPanels(const CutoutMesh& paint) {
        const Fairing& on = m_fairing;
        const Outline panel{
            on.beside(0.200f, 0.476f),
            on.beside(0.314f, 0.536f),
            on.beside(0.400f, 0.545f),
            on.beside(0.462f, 0.500f),
            on.beside(0.452f, 0.428f, 0.04f),
            on.beside(0.420f, 0.350f, 0.05f),
            on.beside(0.402f, 0.262f, 0.05f),
            on.beside(0.402f, 0.150f, 0.012f),
            on.beside(-0.359f, 0.144f, 0.006f),
            on.beside(-0.297f, 0.183f, 0.02f),
            on.beside(-0.218f, 0.196f, 0.03f),
            on.beside(-0.140f, 0.242f, 0.01f),
            on.beside(-0.020f, 0.274f, 0.02f),
            on.beside(0.133f, 0.268f),
            on.beside(0.194f, 0.292f),
            on.beside(0.245f, 0.429f),
            on.beside(0.212f, 0.460f)};
        std::vector<Outline> slots;
        if (m_isNear) {
            slots.push_back(
                {on.beside(0.290f, 0.255f, 0.008f),
                 on.beside(0.375f, 0.300f, 0.008f),
                 on.beside(0.372f, 0.270f, 0.01f),
                 on.beside(0.300f, 0.232f, 0.008f)});
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            addOnFairing(side, panel, slots, paint, -0.011f);
            for (const std::array<float, 2>& at : {std::array{0.150f, 0.215f}, std::array{0.385f, 0.200f}}) {
                const Corner corner = on.beside(at[0], at[1]);
                const Vec3 point = on.at({corner.m_along, corner.m_up}, -0.010f);
                addBolt(side, m_cycle.m_detail, m_cycle.at(point.x, point.y, point.z), LEFT, 0.0085f);
            }
        });
        const ShellMesh pan{
            .m_columns = m_cycle.pieces(8, 2),
            .m_rows = m_cycle.pieces(14, 2),
            .m_thickness = 0.004f,
            .m_outside = {Finish::PAINT}};
        addShell(m_body, pan, [&](float across, float down) {
            const float along = std::lerp(-0.352f, 0.398f, down);
            const Corner edge = on.beside(along, 0.150f);
            const float half = on.at({edge.m_along, edge.m_up}, -0.013f).x;
            const float side = 2.0f * across - 1.0f;
            return m_cycle.at(side * half, 0.150f - 0.014f * (1.0f - std::pow(std::abs(side), 3.0f)), along);
        });
    }

    /// The black panels within the fairing and what holds it on the frame.
    void addStays() {
        if (m_isFar) {
            return;
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            const ShellMesh lining{
                .m_columns = m_cycle.pieces(4, 1),
                .m_rows = m_cycle.pieces(8, 2),
                .m_thickness = 0.004f,
                .m_outside = {Finish::TRIM}};
            addShell(side, lining, [&](float across, float down) {
                const float along = std::lerp(0.690f, 0.250f, down);
                const float up =
                    Curve({{0.25f, 0.770f}, {0.35f, 0.790f}, {0.508f, 0.819f}, {0.648f, 0.834f}, {0.69f, 0.858f}})
                        .at(along);
                const Corner edge = m_fairing.beside(along, up);
                const Vec3 out = m_fairing.at({edge.m_along, edge.m_up}, -0.003f);
                const float inner = std::lerp(0.040f, 0.118f, std::min(1.5f * down, 1.0f));
                const float x = std::lerp(std::min(inner, 0.8f * out.x), out.x, across);
                return m_cycle.at(x, up - 0.034f * (1.0f - across), along);
            });
            const Corner upper = m_fairing.beside(0.420f, 0.690f);
            const Vec3 end = m_fairing.at({upper.m_along, upper.m_up}, -0.003f);
            addRod(
                side,
                m_cycle.at(0.080f, 0.760f, 0.360f),
                m_cycle.at(end.x, end.y, end.z),
                {0.008f, 0.008f},
                m_cycle.pieces(8, 3),
                metal(Metal::BLACK));
            const Corner lower = m_fairing.beside(0.150f, 0.232f);
            const Vec3 foot = m_fairing.at({lower.m_along, lower.m_up}, -0.014f);
            addRod(
                side,
                m_cycle.at(0.090f, 0.330f, 0.100f),
                m_cycle.at(foot.x, foot.y, foot.z),
                {0.008f, 0.008f},
                m_cycle.pieces(8, 3),
                metal(Metal::BLACK));
        });
        addRadiator(
            m_body,
            m_cycle,
            m_cycle.at(0.0f, 0.540f, 0.352f),
            {0.155f, 0.125f, 0.013f},
            Quat::fromAxisAngle(LEFT, 0.24f));
        addRadiator(
            m_body,
            m_cycle,
            m_cycle.at(0.0f, 0.325f, 0.335f),
            {0.105f, 0.050f, 0.011f},
            Quat::fromAxisAngle(LEFT, 0.10f));
        if (m_cycle.m_detail.m_hasRods) {
            addBothSides(m_body, [&](MeshDraft& side) {
                addRod(
                    side,
                    m_cycle.at(0.075f, 0.445f, 0.330f),
                    m_cycle.at(0.075f, 0.335f, 0.336f),
                    {0.011f, 0.011f},
                    m_cycle.pieces(10, 3),
                    {Finish::RUBBER});
            });
        }
    }

    void addScreen() {
        const Windshield kind = m_cycle.m_recipe.m_windshield;
        if (kind == Windshield::NONE) {
            return;
        }
        const float top = kind == Windshield::TALL ? 1.135f : 1.075f;
        MeshDraft& glass = m_cycle.m_parts[Part::BODY].m_glass;
        CutoutMesh mesh = m_cycle.cutout({Finish::GLASS}, 0.003f, 0.0f);
        mesh.m_inside = {Finish::GLASS};
        mesh.m_cell = std::min(mesh.m_cell, 0.12f);
        const Outline screen = bothSides(
            {{0.0f, 0.872f, 0.02f},
             {-0.170f, 0.878f, 0.02f},
             {-0.215f, 0.890f, 0.02f},
             {-0.205f, 0.950f, 0.05f},
             {-0.130f, top - 0.035f, 0.06f},
             {-0.060f, top - 0.004f, 0.03f},
             {0.0f, top, 0.02f}});
        addOnFairing(glass, screen, {}, mesh, 0.0035f);
        for (const float side : {-0.17f, -0.06f, 0.06f, 0.17f}) {
            const Vec3 at = m_fairing.at({side, 0.886f}, 0.005f);
            const Vec3 ahead = m_fairing.at({side, 0.886f}, 0.105f);
            addBolt(
                m_body, m_cycle.m_detail, m_cycle.at(at.x, at.y, at.z), normalize(ahead - at), 0.0055f, {Finish::TRIM});
        }
    }

    /// The instruments and what holds them.
    void addCockpit() {
        if (m_isFar) {
            return;
        }
        const Quat towardsRider = Quat::fromAxisAngle(LEFT, 0.62f);
        const Vec3 dash = m_cycle.at(0.0f, 0.905f, 0.590f);
        m_body.addBox(dash, {0.088f, 0.044f, 0.016f}, 0.010f, m_cycle.pieces(3, 1), {Finish::TRIM}, towardsRider);
        addRod(
            m_body,
            dash,
            m_cycle.onHead(0.0f, -0.075f, 0.010f),
            {0.018f, 0.022f},
            m_cycle.pieces(8, 4),
            metal(Metal::BLACK));
        const Vec3 nose = m_fairing.at({0.0f, 0.856f}, -0.030f);
        addRod(
            m_body,
            dash,
            m_cycle.at(nose.x, nose.y, nose.z),
            {0.014f, 0.014f},
            m_cycle.pieces(8, 4),
            metal(Metal::BLACK));
        if (m_isNear) {
            addPane(
                m_body,
                {dash - rotate(towardsRider, {0.0f, 0.0f, 0.0175f}), towardsRider},
                0.072f,
                0.034f,
                {Finish::SCREEN});
        }
    }

    void addTank() {
        const std::vector<SkinLine> lines{
            {{{0.0f, 0.850f, -0.178f},
              {0.0f, 0.925f, -0.135f},
              {0.0f, 0.982f, -0.050f},
              {0.0f, 1.002f, 0.055f},
              {0.0f, 0.998f, 0.165f},
              {0.0f, 0.968f, 0.262f},
              {0.0f, 0.900f, 0.345f}}},
            {{{0.048f, 0.847f, -0.176f},
              {0.072f, 0.915f, -0.130f},
              {0.092f, 0.968f, -0.048f},
              {0.102f, 0.988f, 0.055f},
              {0.102f, 0.984f, 0.165f},
              {0.086f, 0.955f, 0.258f},
              {0.056f, 0.894f, 0.338f}}},
            {{{0.082f, 0.836f, -0.166f},
              {0.122f, 0.880f, -0.118f},
              {0.153f, 0.920f, -0.045f},
              {0.166f, 0.942f, 0.055f},
              {0.166f, 0.942f, 0.165f},
              {0.142f, 0.922f, 0.250f},
              {0.090f, 0.880f, 0.322f}},
             true},
            {{{0.080f, 0.826f, -0.158f},
              {0.106f, 0.850f, -0.110f},
              {0.126f, 0.872f, -0.042f},
              {0.136f, 0.888f, 0.055f},
              {0.140f, 0.902f, 0.165f},
              {0.126f, 0.896f, 0.248f},
              {0.086f, 0.868f, 0.316f}}},
            {{{0.074f, 0.806f, -0.150f},
              {0.104f, 0.815f, -0.105f},
              {0.128f, 0.822f, -0.040f},
              {0.138f, 0.836f, 0.055f},
              {0.140f, 0.862f, 0.165f},
              {0.124f, 0.864f, 0.245f},
              {0.078f, 0.846f, 0.310f}}}};
        addBothSides(m_body, [&](MeshDraft& side) { skinOf(lines).addTo(side, m_cycle.skin(26, 4, {Finish::PAINT})); });
        if (!m_isNear) {
            return;
        }
        const Vec3 cap = m_cycle.at(0.0f, 0.996f, 0.120f);
        const std::array outline{
            LathePoint{0.040f, -0.006f, 0.8f},
            LathePoint{0.040f, 0.003f},
            LathePoint{0.036f, 0.005f},
            LathePoint{0.027f, 0.005f},
            LathePoint{0.026f, 0.003f},
            LathePoint{0.0f, 0.003f}};
        m_body.addLathe(cap, normalize(Vec3{0.0f, 1.0f, 0.02f}), outline, m_cycle.pieces(32, 10), metal(Metal::BLACK));
        for (const float angle : evenly(0.0f, 4.0f * QUARTER * 5.0f / 6.0f, 5)) {
            addBolt(
                m_body,
                m_cycle.m_detail,
                cap + Vec3{0.0315f * std::sin(angle), 0.005f, 0.0315f * std::cos(angle)},
                {0.0f, 1.0f, 0.0f},
                0.003f);
        }
    }

    [[nodiscard]] Skin skinOf(std::vector<SkinLine> lines) const {
        for (SkinLine& line : lines) {
            for (Vec3& point : line.m_points) {
                point = m_cycle.at(point.x, point.y, point.z);
            }
        }
        return Skin(std::move(lines));
    }

    /// The saddle between the tank and the tail, with the panels for the knees below the tank.
    void addSaddle() {
        const std::vector<SkinLine> lines{
            {{{0.0f, 0.938f, -0.548f},
              {0.0f, 0.914f, -0.490f},
              {0.0f, 0.882f, -0.410f},
              {0.0f, 0.858f, -0.320f},
              {0.0f, 0.846f, -0.230f},
              {0.0f, 0.848f, -0.150f},
              {0.0f, 0.836f, -0.108f}}},
            {{{0.058f, 0.932f, -0.548f},
              {0.074f, 0.909f, -0.490f},
              {0.090f, 0.880f, -0.410f},
              {0.098f, 0.858f, -0.320f},
              {0.084f, 0.845f, -0.230f},
              {0.050f, 0.845f, -0.150f},
              {0.028f, 0.834f, -0.108f}}},
            {{{0.084f, 0.914f, -0.546f},
              {0.104f, 0.890f, -0.490f},
              {0.124f, 0.858f, -0.410f},
              {0.132f, 0.834f, -0.320f},
              {0.114f, 0.822f, -0.230f},
              {0.074f, 0.828f, -0.150f},
              {0.040f, 0.822f, -0.108f}}},
            {{{0.086f, 0.888f, -0.542f},
              {0.106f, 0.858f, -0.490f},
              {0.124f, 0.822f, -0.410f},
              {0.128f, 0.788f, -0.320f},
              {0.110f, 0.780f, -0.230f},
              {0.072f, 0.796f, -0.150f},
              {0.040f, 0.800f, -0.108f}}}};
        addBothSides(m_body, [&](MeshDraft& side) {
            skinOf(lines).addTo(side, m_cycle.skin(22, 4, {Finish::SEAT}));
            if (m_isFar) {
                return;
            }
            const Outline knee{
                {-0.230f, 0.784f, 0.01f},
                {-0.150f, 0.806f},
                {-0.090f, 0.826f},
                {0.052f, 0.842f, 0.05f},
                {0.173f, 0.868f},
                {0.290f, 0.872f, 0.02f},
                {0.316f, 0.852f, 0.01f},
                {0.159f, 0.774f, 0.05f},
                {0.006f, 0.698f},
                {-0.082f, 0.728f, 0.03f}};
            addPanel(
                side, m_cycle, knee, {}, m_cycle.cutout({Finish::TRIM}, 0.004f, 0.002f), [](float along, float up) {
                    const float base =
                        Curve({{-0.23f, 0.108f}, {-0.08f, 0.132f}, {0.10f, 0.142f}, {0.32f, 0.094f}}).at(along);
                    return base - 0.10f * std::max(0.80f - up, 0.0f);
                });
            const Outline cover{
                {-0.430f, 0.758f, 0.01f},
                {-0.357f, 0.790f, 0.02f},
                {-0.208f, 0.782f},
                {-0.070f, 0.722f, 0.02f},
                {-0.106f, 0.640f, 0.03f},
                {-0.170f, 0.622f, 0.03f},
                {-0.290f, 0.672f, 0.04f}};
            addPanel(
                side, m_cycle, cover, {}, m_cycle.cutout(metal(Metal::BLACK), 0.004f, 0.002f), [](float along, float) {
                    return Curve({{-0.43f, 0.104f}, {-0.30f, 0.112f}, {-0.07f, 0.124f}}).at(along);
                });
        });
    }

    /// How far out the side of the tail is at its upper edge.
    [[nodiscard]] static float tailAt(float along) {
        return Curve({{-0.912f, 0.010f},
                      {-0.860f, 0.036f},
                      {-0.780f, 0.062f},
                      {-0.690f, 0.083f},
                      {-0.600f, 0.101f},
                      {-0.500f, 0.119f},
                      {-0.400f, 0.132f},
                      {-0.300f, 0.135f},
                      {-0.240f, 0.126f}})
            .softAt(along, SOFTNESS);
    }

    /// The upper and the lower edge of its side.
    [[nodiscard]] static float tailTopAt(float along) {
        return Curve({{-0.912f, 1.060f}, {-0.780f, 1.042f}, {-0.610f, 1.012f}}).at(along);
    }

    [[nodiscard]] static float tailFootAt(float along) {
        return Curve({{-0.912f, 1.048f},
                      {-0.850f, 1.012f},
                      {-0.690f, 0.886f},
                      {-0.631f, 0.842f},
                      {-0.505f, 0.784f},
                      {-0.399f, 0.744f}})
            .at(along);
    }

    [[nodiscard]] static float tailSideAt(float along, float up) {
        const float middle = 0.5f * (tailTopAt(std::min(along, -0.61f)) + tailFootAt(along));
        const float below = std::max(middle - up, 0.0f);
        const float above = std::max(up - middle, 0.0f);
        return tailAt(along) + 0.004f - 0.34f * below - 0.10f * above;
    }

    void addTail() {
        const Outline panel{
            {-0.912f, 1.060f, 0.004f},
            {-0.780f, 1.042f, 0.05f},
            {-0.606f, 1.011f, 0.012f},
            {-0.553f, 0.930f, 0.02f},
            {-0.499f, 0.905f, 0.03f},
            {-0.412f, 0.862f, 0.04f},
            {-0.335f, 0.820f, 0.04f},
            {-0.245f, 0.780f, 0.006f},
            {-0.378f, 0.758f, 0.02f},
            {-0.399f, 0.742f, 0.01f},
            {-0.505f, 0.784f, 0.05f},
            {-0.631f, 0.842f, 0.05f},
            {-0.690f, 0.886f, 0.05f},
            {-0.850f, 1.012f, 0.05f},
            {-0.900f, 1.046f, 0.005f}};
        std::vector<Outline> vents;
        if (m_isNear) {
            vents.push_back(
                {{-0.748f, 0.998f, 0.006f},
                 {-0.640f, 0.978f, 0.012f},
                 {-0.622f, 0.950f, 0.010f},
                 {-0.700f, 0.972f, 0.012f}});
        }
        CutoutMesh paint = m_cycle.cutout({Finish::PAINT}, 0.005f, 0.003f);
        const std::size_t rows = m_cycle.pieces(10, 2);
        addBothSides(m_body, [&](MeshDraft& side) { addPanel(side, m_cycle, panel, vents, paint, tailSideAt); });
        const ShellMesh deck{
            .m_columns = m_cycle.pieces(8, 2), .m_rows = rows, .m_thickness = 0.004f, .m_outside = {Finish::PAINT}};
        addShell(m_body, deck, [&](float across, float down) {
            const float along = std::lerp(-0.910f, -0.600f, down);
            const float side = 1.0f - 2.0f * across;
            const float half = tailSideAt(along, tailTopAt(along)) - 0.002f;
            const float crown = 0.16f * half * (1.0f - side * side);
            return m_cycle.at(side * half, tailTopAt(along) - 0.002f + crown, along);
        });
        const ShellMesh tray{
            .m_columns = m_cycle.pieces(6, 2),
            .m_rows = m_cycle.pieces(12, 2),
            .m_thickness = 0.004f,
            .m_outside = metal(Metal::BLACK)};
        addShell(m_body, tray, [&](float across, float down) {
            const float along = std::lerp(-0.765f, -0.330f, down);
            const float side = 2.0f * across - 1.0f;
            const float foot = tailFootAt(along);
            const float half = tailSideAt(along, foot) - 0.004f;
            return m_cycle.at(side * half, foot + 0.006f - 0.012f * (1.0f - side * side), along);
        });
        addTailLamp();
        addPillion();
    }

    /// The lamp between the sides of the tail, beneath its tip.
    void addTailLamp() {
        const std::size_t columns = m_cycle.pieces(12, 4);
        const std::size_t rows = m_cycle.pieces(8, 2);
        const auto lens = [&](std::size_t column, std::size_t row) {
            const float side = 2.0f * static_cast<float>(column) / static_cast<float>(columns) - 1.0f;
            const float down = static_cast<float>(row) / static_cast<float>(rows);
            const float along = std::lerp(-0.898f, -0.760f, down);
            const float foot = tailFootAt(along);
            const float half = tailSideAt(along, foot) - 0.002f;
            const float bulge = (0.010f + 0.012f * down) * (1.0f - side * side);
            const Vec3 point = m_cycle.at(side * half, foot + 0.003f - 0.7f * bulge, along - 0.7f * bulge);
            return SheetPoint{.m_position = point, .m_place = {side, 1.0f - 2.0f * down}};
        };
        m_body.add(Loft(columns + 1, rows + 1, lens).whole(), tailLampOf(m_cycle));
    }

    /// The pad for a second rider, with its foot rests.
    void addPillion() {
        if (m_isFar) {
            return;
        }
        const auto edge = [&](float along) { return tailTopAt(along) + 0.004f; };
        const std::vector<SkinLine> lines{
            {{{0.0f, edge(-0.785f) + 0.004f, -0.785f},
              {0.0f, edge(-0.745f) + 0.024f, -0.745f},
              {0.0f, edge(-0.680f) + 0.034f, -0.680f},
              {0.0f, edge(-0.620f) + 0.036f, -0.615f},
              {0.0f, 1.020f, -0.578f},
              {0.0f, 0.965f, -0.552f},
              {0.0f, 0.900f, -0.540f}}},
            {{{0.028f, edge(-0.785f) + 0.002f, -0.783f},
              {0.042f, edge(-0.745f) + 0.018f, -0.745f},
              {0.056f, edge(-0.680f) + 0.028f, -0.680f},
              {0.066f, edge(-0.620f) + 0.030f, -0.615f},
              {0.072f, 1.012f, -0.578f},
              {0.076f, 0.960f, -0.552f},
              {0.078f, 0.900f, -0.540f}}},
            {{{0.034f, edge(-0.785f) - 0.006f, -0.781f},
              {0.054f, edge(-0.745f) - 0.004f, -0.745f},
              {0.074f, edge(-0.680f) - 0.004f, -0.680f},
              {0.088f, edge(-0.620f) - 0.004f, -0.615f},
              {0.095f, 0.988f, -0.584f},
              {0.099f, 0.945f, -0.560f},
              {0.098f, 0.895f, -0.548f}}}};
        const Outline hanger{
            {-0.498f, 0.802f, 0.006f},
            {-0.402f, 0.768f, 0.006f},
            {-0.416f, 0.752f, 0.006f},
            {-0.556f, 0.634f, 0.010f},
            {-0.592f, 0.646f, 0.010f}};
        const std::array window{Outline{
            {-0.492f, 0.775f, 0.006f},
            {-0.440f, 0.755f, 0.006f},
            {-0.556f, 0.660f, 0.006f},
            {-0.568f, 0.668f, 0.006f}}};
        addBothSides(m_body, [&](MeshDraft& side) {
            skinOf(lines).addTo(side, m_cycle.skin(20, 4, {Finish::SEAT}));
            if (!m_isNear) {
                return;
            }
            CutoutMesh mesh = m_cycle.cutout(metal(Metal::ALUMINIUM), 0.010f, 0.002f);
            mesh.m_inside = mesh.m_outside;
            mesh.m_cell = 1.0f;
            addPanel(
                side, m_cycle, hanger, window, mesh, [](float, float up) { return 0.111f + 0.10f * (0.80f - up); });
            const Vec3 hinge = m_cycle.at(0.126f, 0.646f, -0.573f);
            addRod(
                side, hinge, hinge + LEFT * 0.016f, {0.012f, 0.012f}, m_cycle.pieces(10, 4), metal(Metal::ALUMINIUM));
            const Vec3 peg = hinge + LEFT * 0.012f;
            const Vec3 way = normalize(Vec3{0.34f, 0.72f, -0.36f});
            addRod(side, peg, peg + way * 0.085f, {0.0085f, 0.0105f}, m_cycle.pieces(10, 4), {Finish::RUBBER});
        });
    }

    /// The two beams from the head to where the rear arm is hinged.
    void addFrame() {
        const Outline beam{
            {0.505f, 0.795f, 0.01f},
            {0.345f, 0.850f, 0.05f},
            {0.199f, 0.782f, 0.05f},
            {-0.043f, 0.700f, 0.05f},
            {-0.135f, 0.645f, 0.03f},
            {-0.180f, 0.585f, 0.03f},
            {-0.192f, 0.520f, 0.04f},
            {-0.208f, 0.395f, 0.03f},
            {-0.178f, 0.330f, 0.02f},
            {-0.118f, 0.344f, 0.02f},
            {-0.112f, 0.410f, 0.04f},
            {-0.092f, 0.483f, 0.04f},
            {-0.070f, 0.545f, 0.04f},
            {0.011f, 0.594f, 0.05f},
            {0.082f, 0.616f, 0.05f},
            {0.195f, 0.672f, 0.05f},
            {0.330f, 0.722f, 0.05f},
            {0.535f, 0.705f, 0.01f}};
        const Curve out(
            {{-0.20f, 0.116f}, {-0.06f, 0.128f}, {0.08f, 0.140f}, {0.22f, 0.128f}, {0.36f, 0.086f}, {0.50f, 0.038f}});
        const Dress dress = metal(Metal::ALUMINIUM);
        addBothSides(m_body, [&](MeshDraft& side) {
            CutoutMesh mesh = m_cycle.cutout(dress, 0.028f, 0.005f);
            mesh.m_inside = dress;
            addPanel(side, m_cycle, beam, {}, mesh, [&](float along, float) { return out.at(along); });
            if (!m_isNear) {
                return;
            }
            const Outline recess{
                {0.300f, 0.798f, 0.02f},
                {0.190f, 0.744f, 0.05f},
                {-0.030f, 0.668f, 0.04f},
                {-0.020f, 0.640f, 0.03f},
                {0.190f, 0.708f, 0.05f},
                {0.310f, 0.756f, 0.02f}};
            CutoutMesh sunk = m_cycle.cutout(dress, 0.006f, 0.0025f);
            addPanel(side, m_cycle, recess, {}, sunk, [&](float along, float) { return out.at(along) + 0.0035f; });
            const Vec3& hinge = m_cycle.m_frame.m_cycle.m_rearHinge;
            const Vec3 pivot{m_cycle.at(0.116f, 0.0f, 0.0f).x, hinge.y, hinge.z};
            addRod(
                side,
                pivot - LEFT * 0.01f,
                pivot + LEFT * 0.006f,
                {0.026f, 0.024f},
                m_cycle.pieces(20, 6),
                {Finish::STEEL});
            addRod(side, pivot, pivot + LEFT * 0.010f, {0.014f, 0.013f}, 6, metal(Metal::BLACK));
            for (const std::array<float, 2>& at :
                 {std::array{-0.045f, 0.632f},
                  std::array{0.350f, 0.742f},
                  std::array{0.440f, 0.750f},
                  std::array{-0.150f, 0.560f}}) {
                const Vec3 bolt = m_cycle.at(out.at(at[0]) + 0.001f, at[1], at[0]);
                addBolt(side, m_cycle.m_detail, bolt, LEFT, 0.0095f);
            }
        });
        const std::array airbox{
            PodCut{{0.0f, 0.720f, -0.420f}, 0.060f, 0.030f, 0.030f, 4.0f},
            PodCut{{0.0f, 0.715f, -0.200f}, 0.090f, 0.055f, 0.060f, 4.0f},
            PodCut{{0.0f, 0.740f, -0.020f}, 0.112f, 0.075f, 0.100f, 4.0f},
            PodCut{{0.0f, 0.755f, 0.200f}, 0.100f, 0.085f, 0.110f, 4.0f},
            PodCut{{0.0f, 0.770f, 0.360f}, 0.045f, 0.060f, 0.060f, 4.0f}};
        m_cycle.body(airbox).addTo(m_body, m_cycle.pod(6, 12, {Finish::TRIM}, 0.7f));
    }

    void addEngine() {
        addMotor(
            m_cycle,
            {.m_middle = {0.0f, 0.415f, 0.015f},
             .m_half = {0.150f, 0.130f, 0.195f},
             .m_head = {0.0f, 0.655f, 0.185f},
             .m_halfWide = 0.122f,
             .m_halfDeep = 0.082f});
        addPegs(m_cycle, m_cycle.at(0.129f, 0.0f, 0.0f).x);
        addExhausts(
            m_body,
            m_cycle,
            m_plan,
            0.80f,
            {{-0.030f, 0.200f, 0.110f}, {-0.040f, 0.204f, -0.020f}, {-0.085f, 0.235f, -0.140f}});
        if (m_cycle.m_detail.m_hasRods) {
            const std::size_t sides = m_cycle.pieces(14, 3);
            for (const float across : {-0.090f, -0.030f, 0.030f, 0.090f}) {
                const auto pipe = smoothLine(
                    {m_cycle.at(across, 0.575f, 0.215f),
                     m_cycle.at(across, 0.535f, 0.302f),
                     m_cycle.at(across, 0.420f, 0.322f),
                     m_cycle.at(0.95f * across, 0.270f, 0.285f),
                     m_cycle.at(0.62f * across, 0.202f, 0.180f),
                     m_cycle.at(0.25f * across - 0.020f, 0.200f, 0.050f)},
                    m_cycle.pieces(4, 1));
                m_body.addTube(pipe, 0.0175f, sides, metal(Metal::SCORCHED), 0.9f);
            }
        }
        if (!m_isNear) {
            return;
        }
        addDamper(m_body, m_cycle.at(0.0f, 0.690f, -0.225f), m_cycle.at(0.0f, 0.395f, -0.250f), m_cycle);
        addStand(
            m_body,
            m_cycle,
            m_cycle.at(0.108f, 0.336f, -0.145f),
            m_cycle.at(0.150f, 0.190f, -0.385f),
            metal(Metal::BLACK));
        addCable(
            m_body,
            m_cycle.m_detail,
            {m_cycle.at(-0.110f, 0.560f, 0.346f),
             m_cycle.at(-0.150f, 0.500f, 0.270f),
             m_cycle.at(-0.118f, 0.430f, 0.140f)},
            0.013f,
            {Finish::RUBBER});
        addCable(
            m_body,
            m_cycle.m_detail,
            {m_cycle.at(0.120f, 0.620f, 0.340f),
             m_cycle.at(0.140f, 0.620f, 0.250f),
             m_cycle.at(0.110f, 0.610f, 0.190f)},
            0.013f,
            {Finish::RUBBER});
    }

    void addFront() {
        const Vec3 axle = m_cycle.m_frame.wheelMiddle(0, true);
        const float disc = discPlace(m_cycle.m_frame);
        const float across = disc + 0.036f;
        const float radius = m_cycle.m_frame.frontAxle().m_wheelRadius;
        const Vec3& axis = m_cycle.m_frame.m_cycle.m_headAxis;
        addFork(
            m_cycle,
            {.m_across = across,
             .m_ahead = 0.028f,
             .m_upperRadius = 0.027f,
             .m_lowerRadius = 0.0215f,
             .m_upperEnd = -0.300f,
             .m_upper = metal(Metal::GOLD)});
        const Mudguard guard{
            .m_middle = axle,
            .m_radius = radius + 0.024f,
            .m_halfWide = 0.5f * m_cycle.m_frame.frontAxle().m_tyreWidth + 0.013f,
            .m_drop = 0.052f,
            .m_from = -1.30f,
            .m_to = 0.62f};
        addMudguard(m_cycle.m_frontHub, guard, m_cycle, {Finish::PAINT});
        const auto around = [&](float angle, float share, float round) {
            return Corner{share * radius * std::sin(angle), share * radius * std::cos(angle), round};
        };
        const Outline cheek{
            around(-1.10f, 0.94f, 0.01f),
            around(-0.45f, 0.965f, 0.05f),
            around(0.20f, 0.94f, 0.01f),
            around(-0.12f, 0.76f, 0.04f),
            around(-0.28f, 0.62f, 0.02f),
            around(-0.56f, 0.60f, 0.02f),
            around(-0.80f, 0.78f, 0.05f)};
        addBothSides(m_cycle.m_frontHub, [&](MeshDraft& side) {
            addCaliper(
                side,
                axle,
                {.m_across = disc,
                 .m_radius = DISC_RADIUS,
                 .m_angle = -1.02f,
                 .m_mount = Vec3{across, axle.y, axle.z} + axis * 0.085f},
                m_cycle);
            if (m_isFar) {
                return;
            }
            addCutout(side, cheek, {}, m_cycle.cutout({Finish::PAINT}, 0.004f, 0.002f), [&](const Vec2& place) {
                const float away = std::hypot(place.x, place.y) / radius;
                return axle +
                       Vec3{
                           guard.m_halfWide + 0.014f * std::clamp((0.94f - away) / 0.3f, 0.0f, 1.0f), place.y, place.x};
            });
            for (const float up : {0.200f, 0.245f}) {
                const Vec3 leg = Vec3{across, axle.y, axle.z} + axis * up;
                addRod(side, {guard.m_halfWide - 0.002f, leg.y, leg.z}, leg, {0.006f, 0.006f}, 6, {Finish::STEEL});
            }
        });
    }

    void addRear() {
        addSwingarm(m_cycle, {.m_disc = REAR_DISC_RADIUS, .m_isBraced = true});
        if (m_isFar) {
            return;
        }
        const Axle& rear = m_cycle.m_frame.lastAxle();
        const Vec3 axle = m_cycle.m_frame.wheelMiddle(1, true);
        const Mudguard guard{
            .m_middle = axle,
            .m_radius = rear.m_wheelRadius + 0.016f,
            .m_halfWide = 0.47f * rear.m_tyreWidth,
            .m_drop = 0.030f,
            .m_from = 0.02f,
            .m_to = 1.12f};
        addMudguard(m_cycle.m_rearHub, guard, m_cycle, metal(Metal::BLACK));
        const float reach = chainOf(m_cycle.m_frame).m_across + 0.022f;
        addBothSides(m_cycle.m_rearHub, [&](MeshDraft& side) {
            const Outline ear{
                {0.62f, guard.m_halfWide - 0.012f, 0.0f},
                {1.02f, guard.m_halfWide - 0.012f, 0.0f},
                {0.94f, reach, 0.012f},
                {0.72f, reach, 0.012f}};
            addCutout(side, ear, {}, m_cycle.cutout(metal(Metal::BLACK), 0.005f, 0.0015f), [&](const Vec2& place) {
                const float out = guard.m_radius - guard.m_drop * std::min(place.y / guard.m_halfWide, 1.0f);
                return axle + Vec3{place.y, out * std::cos(place.x), out * std::sin(place.x)};
            });
        });
    }

    CycleDraft& m_cycle;
    const CyclePlan& m_plan;
    MeshDraft& m_body;
    Fairing m_fairing{};
    bool m_isNear = true;
    bool m_isFar = false;
};

}  // namespace

void addRacingBike(CycleDraft& cycle, const CyclePlan& plan) {
    RacingBike(cycle, plan).build();
}

}  // namespace MakersDozen::Vehicles
