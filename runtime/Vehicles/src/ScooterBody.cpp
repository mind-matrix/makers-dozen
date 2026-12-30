#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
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

constexpr float DISC_RADIUS = 0.105f;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};

constexpr float SHIELD_SOFTNESS = 0.05f;

/// The shield in front of the legs of the usual scooter.
class Shield final {
public:
    /// How far ahead its front is, by how far across and up.
    [[nodiscard]] float frontAt(float across, float up) const {
        const float edge = edgeAt(up);
        return edge + (m_middle.softAt(up, SHIELD_SOFTNESS) - edge) * noseAt(across / widthAt(up));
    }

    /// The same for the side that faces the rider.
    [[nodiscard]] float backAt(float across, float up) const {
        const float share = std::min(std::abs(across) / widthAt(up), 1.0f);
        const float edge = edgeAt(up) - 0.004f;
        return edge + (m_back.softAt(up, SHIELD_SOFTNESS) - edge) * (1.0f - std::pow(share, 3.6f));
    }

    [[nodiscard]] float edgeAt(float up) const {
        return m_edge.softAt(up, SHIELD_SOFTNESS);
    }

    /// Half its width.
    [[nodiscard]] float widthAt(float up) const {
        return m_width.softAt(up, 0.02f);
    }

private:
    /// How much of the way from the edges to the middle it comes forwards at `share` of its half width.
    [[nodiscard]] float noseAt(float share) const {
        return m_nose.softAt(std::min(std::abs(share), 1.0f), 0.08f);
    }

    Curve m_middle{
        {{0.215f, 0.215f},
         {0.235f, 0.300f},
         {0.290f, 0.362f},
         {0.370f, 0.398f},
         {0.450f, 0.432f},
         {0.520f, 0.482f},
         {0.585f, 0.527f},
         {0.660f, 0.520f},
         {0.780f, 0.472f},
         {0.900f, 0.412f},
         {0.985f, 0.362f}}};
    Curve m_edge{
        {{0.215f, 0.200f},
         {0.235f, 0.268f},
         {0.290f, 0.322f},
         {0.370f, 0.360f},
         {0.450f, 0.385f},
         {0.520f, 0.398f},
         {0.585f, 0.402f},
         {0.660f, 0.395f},
         {0.780f, 0.368f},
         {0.900f, 0.328f},
         {0.985f, 0.290f}}};
    Curve m_width{
        {{0.215f, 0.118f},
         {0.235f, 0.158f},
         {0.290f, 0.174f},
         {0.370f, 0.184f},
         {0.450f, 0.190f},
         {0.520f, 0.193f},
         {0.585f, 0.191f},
         {0.660f, 0.181f},
         {0.780f, 0.151f},
         {0.900f, 0.110f},
         {0.985f, 0.078f}}};
    Curve m_back{
        {{0.290f, 0.190f},
         {0.370f, 0.232f},
         {0.450f, 0.262f},
         {0.585f, 0.280f},
         {0.700f, 0.274f},
         {0.820f, 0.250f},
         {0.985f, 0.206f}}};
    Curve m_nose{{{0.0f, 1.0f}, {0.24f, 0.96f}, {0.50f, 0.76f}, {0.74f, 0.28f}, {0.88f, 0.08f}, {1.0f, 0.0f}}};
};

/// Puts the bodywork of a scooter around its frame.
class Scooter final {
public:
    Scooter(CycleDraft& cycle, const CyclePlan& plan) :
            m_cycle(cycle),
            m_plan(plan),
            m_body(cycle[Part::BODY]),
            m_isNear(cycle.m_detail.m_hasMarks),
            m_isFar(cycle.m_detail.m_isFar) {
    }

    void build() {
        addShield();
        addTray();
        addFloor();
        addBack();
        addCowls();
        addTail();
        addSaddle();
        addHeadset();
        addScreen();
        addFront();
        addEngine();
        addHandlebars(m_cycle, m_cycle.onHead(0.0f, 0.095f, 0.0f));
        addMirrors(m_cycle, m_plan, MirrorKind::ROUND, {Finish::BRIGHT}, {Finish::BRIGHT});
        addPlateHolder(m_cycle, m_plan.m_plateFoot, m_plan.m_plate);
        addLuggage(
            m_cycle,
            m_cycle.at(0.0f, 0.830f, -0.825f),
            m_cycle.at(0.0f, 0.830f, -1.080f),
            m_cycle.at(0.040f, 0.655f, -0.842f),
            0.100f);
    }

private:
    using Outlines = std::vector<Outline>;

    [[nodiscard]] Skin skinOf(std::vector<SkinLine> lines) const {
        for (SkinLine& line : lines) {
            for (Vec3& point : line.m_points) {
                point = m_cycle.at(point.x, point.y, point.z);
            }
        }
        return Skin(std::move(lines));
    }

    /// Lays `outline`, which is seen from the front, on the shield, `proud` in front of it.
    void addOnShield(
        MeshDraft& draft,
        const Outline& outline,
        std::span<const Outline> holes,
        const CutoutMesh& mesh,
        float proud) const {
        addCutout(draft, outline, holes, mesh, [&](const Vec2& at) {
            return m_cycle.at(-at.x, at.y, m_shield.frontAt(at.x, at.y) + proud);
        });
    }

    /// The same for its other side, seen from the saddle.
    void addOnTray(
        MeshDraft& draft,
        const Outline& outline,
        std::span<const Outline> holes,
        const CutoutMesh& mesh,
        float proud) const {
        addCutout(draft, outline, holes, mesh, [&](const Vec2& at) {
            return m_cycle.at(at.x, at.y, m_shield.backAt(at.x, at.y) - proud);
        });
    }

    [[nodiscard]] Outline shieldOutline(float least, float narrower) const {
        Outline outline;
        for (const float up :
             {0.985f, 0.900f, 0.780f, 0.660f, 0.585f, 0.520f, 0.450f, 0.370f, 0.290f, 0.240f, 0.216f}) {
            if (up >= least) {
                outline.push_back({narrower - m_shield.widthAt(up), up, 0.03f});
            }
        }
        const std::size_t half = outline.size();
        for (std::size_t corner = half; corner-- > 0;) {
            outline.push_back({-outline[corner].m_along, outline[corner].m_up, 0.03f});
        }
        return outline;
    }

    void addShield() {
        const Outline flasher = ringOf(-0.122f, 0.690f, 0.026f, 14);
        const Outline lamp{
            {-0.148f, 0.768f, 0.010f}, {-0.156f, 0.716f, 0.012f}, {-0.068f, 0.668f, 0.016f}, {-0.054f, 0.700f, 0.012f}};
        const bool isInShield = !m_plan.m_lampSteers;
        Outline eye = isInShield ? lamp : flasher;
        Outlines eyes{eye};
        std::ranges::reverse(eye);
        for (Corner& corner : eye) {
            corner.m_along = -corner.m_along;
        }
        eyes.push_back(std::move(eye));
        const Dress lens = isInShield ? headLampOf(m_cycle) : Dress{Finish::INDICATOR};
        Outlines holes;
        if (m_isNear) {
            holes = eyes;
        }
        CutoutMesh paint = m_cycle.cutout({Finish::PAINT}, 0.005f, 0.0025f);
        paint.m_cell *= m_isFar ? 0.30f : 0.55f;
        addOnShield(m_body, shieldOutline(0.0f, 0.0f), holes, paint, 0.0f);
        if (!m_isFar) {
            CutoutMesh glass = m_cycle.cutout(lens, 0.0f, 0.0f);
            glass.m_isLamp = true;
            glass.m_hasBack = false;
            glass.m_cell = std::min(glass.m_cell, 0.04f);
            for (const Outline& outline : eyes) {
                addOnShield(m_body, outline, {}, glass, m_isNear ? -0.0030f : 0.002f);
            }
        }
        if (!m_isNear) {
            return;
        }
        if (m_cycle.m_recipe.m_grille != Grille::NONE) {
            const Outline horn{
                {-0.022f, 0.880f, 0.012f},
                {-0.028f, 0.780f, 0.014f},
                {0.0f, 0.756f, 0.014f},
                {0.028f, 0.780f, 0.014f},
                {0.022f, 0.880f, 0.012f},
                {0.0f, 0.892f, 0.012f}};
            CutoutMesh rim = m_cycle.cutout({Finish::BRIGHT}, 0.004f, 0.002f);
            rim.m_cell *= 0.5f;
            addOnShield(m_body, horn, {}, rim, 0.0040f);
            Outline inner = horn;
            for (Corner& corner : inner) {
                corner.m_along *= 0.76f;
                corner.m_up = std::lerp(0.825f, corner.m_up, 0.92f);
            }
            CutoutMesh mesh = m_cycle.cutout({Finish::GRILLE, FINE_NET}, 0.0f, 0.0f);
            mesh.m_hasBack = false;
            mesh.m_cell = rim.m_cell;
            addOnShield(m_body, inner, {}, mesh, 0.0055f);
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            std::vector<Vec3> bead;
            for (const float up : evenly(0.975f, 0.262f, m_cycle.pieces(26, 8))) {
                bead.push_back(m_cycle.at(m_shield.widthAt(up), up, m_shield.edgeAt(up) - 0.001f));
            }
            side.addTube(bead, 0.0048f, m_cycle.pieces(8, 4), {Finish::BRIGHT});
        });
    }

    /// The side of the shield that faces the rider, with a glove box and a hook for a bag.
    void addTray() {
        CutoutMesh mesh = m_cycle.cutout({Finish::TRIM}, 0.004f, 0.0025f);
        if (!m_isFar) {
            mesh.m_cell *= 0.6f;
        }
        addOnTray(m_body, shieldOutline(0.280f, 0.002f), {}, mesh, 0.0f);
        Outline cap;
        for (const float share : {-0.99f, -0.70f, -0.35f, 0.0f, 0.35f, 0.70f, 0.99f}) {
            const float across = share * m_shield.widthAt(0.985f);
            cap.push_back({across, m_shield.backAt(across, 0.985f) + 0.001f, 0.0f});
        }
        for (const float share : {0.99f, 0.70f, 0.35f, 0.0f, -0.35f, -0.70f, -0.99f}) {
            const float across = share * m_shield.widthAt(0.985f);
            cap.push_back({across, m_shield.frontAt(across, 0.985f) - 0.001f, 0.0f});
        }
        CutoutMesh lid = m_cycle.cutout({Finish::PAINT}, 0.0f, 0.0f);
        lid.m_hasBack = false;
        addCutout(m_body, cap, {}, lid, [&](const Vec2& at) { return m_cycle.at(at.x, 0.985f, at.y); });
        if (!m_isNear) {
            return;
        }
        const Outline box{
            {-0.112f, 0.805f, 0.030f},
            {-0.134f, 0.640f, 0.040f},
            {-0.128f, 0.520f, 0.040f},
            {0.128f, 0.520f, 0.040f},
            {0.134f, 0.640f, 0.040f},
            {0.112f, 0.805f, 0.030f}};
        addOnTray(m_body, box, {}, m_cycle.cutout({Finish::TRIM}, 0.006f, 0.003f), 0.007f);
        const auto onTray = [&](float across, float up, float proud) {
            return m_cycle.at(across, up, m_shield.backAt(across, up) - proud);
        };
        addRod(
            m_body,
            onTray(0.0f, 0.770f, 0.0f),
            onTray(0.0f, 0.770f, 0.012f),
            {0.012f, 0.011f},
            14,
            metal(Metal::STEEL));
        const std::array hook{
            onTray(0.0f, 0.850f, -0.004f),
            onTray(0.0f, 0.852f, 0.034f),
            onTray(0.0f, 0.866f, 0.046f),
            onTray(0.0f, 0.882f, 0.040f)};
        m_body.addTube(smoothLine(hook, m_cycle.pieces(4, 2)), 0.0050f, m_cycle.pieces(8, 4), metal(Metal::STEEL));
        addRod(
            m_body,
            onTray(0.062f, 0.900f, -0.004f),
            onTray(0.062f, 0.900f, 0.010f),
            {0.015f, 0.014f},
            14,
            metal(Metal::BLACK));
        addRod(
            m_body,
            onTray(0.062f, 0.900f, 0.0f),
            onTray(0.062f, 0.900f, 0.013f),
            {0.009f, 0.009f},
            14,
            metal(Metal::STEEL));
    }

    /// Where the feet rest, with a hump along its middle.
    void addFloor() {
        const std::vector<SkinLine> lines{
            {{{0.0f, 0.325f, -0.300f},
              {0.0f, 0.317f, -0.180f},
              {0.0f, 0.315f, -0.040f},
              {0.0f, 0.315f, 0.100f},
              {0.0f, 0.320f, 0.190f},
              {0.0f, 0.352f, 0.262f}}},
            {{{0.062f, 0.324f, -0.300f},
              {0.064f, 0.316f, -0.180f},
              {0.066f, 0.314f, -0.040f},
              {0.066f, 0.314f, 0.100f},
              {0.064f, 0.319f, 0.190f},
              {0.062f, 0.351f, 0.262f}},
             true},
            {{{0.076f, 0.294f, -0.300f},
              {0.080f, 0.286f, -0.180f},
              {0.082f, 0.284f, -0.040f},
              {0.082f, 0.284f, 0.100f},
              {0.080f, 0.289f, 0.190f},
              {0.078f, 0.322f, 0.270f}},
             true},
            {{{0.128f, 0.294f, -0.300f},
              {0.152f, 0.286f, -0.180f},
              {0.163f, 0.284f, -0.040f},
              {0.164f, 0.284f, 0.100f},
              {0.162f, 0.289f, 0.190f},
              {0.160f, 0.322f, 0.270f}},
             true},
            {{{0.136f, 0.280f, -0.300f},
              {0.161f, 0.272f, -0.180f},
              {0.172f, 0.270f, -0.040f},
              {0.173f, 0.270f, 0.100f},
              {0.172f, 0.274f, 0.190f},
              {0.170f, 0.300f, 0.280f}}},
            {{{0.128f, 0.240f, -0.300f},
              {0.148f, 0.228f, -0.180f},
              {0.158f, 0.222f, -0.040f},
              {0.160f, 0.222f, 0.100f},
              {0.158f, 0.226f, 0.190f},
              {0.154f, 0.244f, 0.268f}}},
            {{{0.090f, 0.222f, -0.300f},
              {0.096f, 0.208f, -0.180f},
              {0.100f, 0.202f, -0.040f},
              {0.100f, 0.202f, 0.100f},
              {0.100f, 0.206f, 0.190f},
              {0.100f, 0.226f, 0.256f}}},
            {{{0.0f, 0.220f, -0.300f},
              {0.0f, 0.206f, -0.180f},
              {0.0f, 0.200f, -0.040f},
              {0.0f, 0.200f, 0.100f},
              {0.0f, 0.204f, 0.190f},
              {0.0f, 0.224f, 0.250f}}}};
        const Outline mat{
            {-0.190f, -0.056f, 0.02f}, {-0.190f, 0.056f, 0.02f}, {0.180f, 0.056f, 0.02f}, {0.180f, -0.056f, 0.02f}};
        addBothSides(m_body, [&](MeshDraft& side) {
            skinOf(lines).addTo(side, m_cycle.skin(14, 2, {Finish::PAINT}));
            if (m_isFar) {
                return;
            }
            for (const float across : {0.094f, 0.110f, 0.126f, 0.142f}) {
                side.addBox(
                    m_cycle.at(across, 0.2865f, 0.012f),
                    {0.0042f, 0.0040f, 0.158f},
                    m_isNear ? 0.002f : 0.0f,
                    m_isNear ? 1 : 0,
                    {Finish::RUBBER});
                if (!m_isNear) {
                    break;
                }
            }
            if (m_isNear) {
                side.addBox(m_cycle.at(0.158f, 0.294f, -0.225f), {0.036f, 0.010f, 0.032f}, 0.006f, 2, {Finish::RUBBER});
            }
        });
        if (!m_isFar) {
            addCutout(m_body, mat, {}, m_cycle.cutout({Finish::RUBBER}, 0.004f, 0.002f), [&](const Vec2& at) {
                return m_cycle.at(at.y, 0.3185f, at.x - 0.010f);
            });
        }
    }

    /// The bodywork below the saddle.
    void addBack() {
        const std::vector<SkinLine> lines{
            {{{0.000f, 0.606f, -0.890f},
              {0.0f, 0.612f, -0.886f},
              {0.0f, 0.690f, -0.822f},
              {0.0f, 0.738f, -0.720f},
              {0.0f, 0.738f, -0.560f},
              {0.0f, 0.720f, -0.380f},
              {0.0f, 0.712f, -0.220f},
              {0.0f, 0.706f, -0.110f},
              {0.0f, 0.690f, -0.056f},
              {0.000f, 0.686f, -0.050f}}},
            {{{0.000f, 0.594f, -0.890f},
              {0.030f, 0.608f, -0.884f},
              {0.056f, 0.684f, -0.820f},
              {0.084f, 0.730f, -0.720f},
              {0.098f, 0.730f, -0.560f},
              {0.100f, 0.713f, -0.380f},
              {0.086f, 0.705f, -0.220f},
              {0.060f, 0.700f, -0.112f},
              {0.026f, 0.686f, -0.060f},
              {0.000f, 0.660f, -0.064f}}},
            {{{0.000f, 0.576f, -0.889f},
              {0.046f, 0.590f, -0.880f},
              {0.084f, 0.655f, -0.818f},
              {0.120f, 0.694f, -0.720f},
              {0.134f, 0.692f, -0.560f},
              {0.134f, 0.678f, -0.380f},
              {0.112f, 0.660f, -0.225f},
              {0.078f, 0.640f, -0.134f},
              {0.032f, 0.622f, -0.092f},
              {0.000f, 0.618f, -0.084f}}},
            {{{0.000f, 0.555f, -0.887f},
              {0.056f, 0.560f, -0.876f},
              {0.100f, 0.592f, -0.816f},
              {0.142f, 0.610f, -0.720f},
              {0.158f, 0.600f, -0.560f},
              {0.156f, 0.580f, -0.380f},
              {0.130f, 0.555f, -0.232f},
              {0.088f, 0.535f, -0.154f},
              {0.036f, 0.520f, -0.120f},
              {0.000f, 0.516f, -0.110f}}},
            {{{0.000f, 0.534f, -0.883f},
              {0.056f, 0.535f, -0.872f},
              {0.104f, 0.520f, -0.814f},
              {0.150f, 0.500f, -0.720f},
              {0.166f, 0.476f, -0.560f},
              {0.166f, 0.450f, -0.380f},
              {0.146f, 0.430f, -0.230f},
              {0.096f, 0.420f, -0.146f},
              {0.040f, 0.415f, -0.104f},
              {0.000f, 0.411f, -0.092f}}},
            {{{0.000f, 0.519f, -0.878f},
              {0.050f, 0.520f, -0.868f},
              {0.098f, 0.490f, -0.812f},
              {0.146f, 0.455f, -0.720f},
              {0.162f, 0.420f, -0.560f},
              {0.166f, 0.375f, -0.380f},
              {0.156f, 0.340f, -0.220f},
              {0.110f, 0.335f, -0.110f},
              {0.050f, 0.330f, -0.050f},
              {0.000f, 0.327f, -0.034f}},
             true},
            {{{0.000f, 0.505f, -0.868f},
              {0.040f, 0.515f, -0.862f},
              {0.086f, 0.480f, -0.806f},
              {0.132f, 0.442f, -0.720f},
              {0.146f, 0.404f, -0.560f},
              {0.146f, 0.340f, -0.380f},
              {0.132f, 0.285f, -0.220f},
              {0.100f, 0.280f, -0.110f},
              {0.050f, 0.290f, -0.050f},
              {0.000f, 0.288f, -0.034f}}}};
        const Skin back = skinOf(lines);
        addBothSides(m_body, [&](MeshDraft& side) { back.addTo(side, m_cycle.skin(24, 2, {Finish::PAINT}, 0.004f)); });
        if (m_isFar) {
            return;
        }
        const std::array liner{
            PodCut{{0.0f, 0.560f, -0.830f}, 0.076f, 0.010f, 0.060f, 3.0f},
            PodCut{{0.0f, 0.560f, -0.700f}, 0.120f, 0.014f, 0.120f, 3.0f},
            PodCut{{0.0f, 0.545f, -0.520f}, 0.136f, 0.080f, 0.130f, 3.0f},
            PodCut{{0.0f, 0.470f, -0.330f}, 0.130f, 0.130f, 0.180f, 3.0f},
            PodCut{{0.0f, 0.420f, -0.200f}, 0.110f, 0.110f, 0.180f, 3.0f}};
        m_cycle.body(liner, 0.010f).addTo(m_body, m_cycle.pod(5, 14, {Finish::TRIM}, 0.6f));
    }

    /// The swollen cover at each side, with a bright line below it and slots for air.
    void addCowls() {
        const std::vector<SkinLine> lines{
            {{{0.036f, 0.618f, -0.872f},
              {0.082f, 0.632f, -0.862f},
              {0.112f, 0.676f, -0.790f},
              {0.142f, 0.694f, -0.690f},
              {0.152f, 0.692f, -0.560f},
              {0.150f, 0.676f, -0.420f},
              {0.138f, 0.644f, -0.300f},
              {0.126f, 0.598f, -0.236f},
              {0.124f, 0.560f, -0.226f}}},
            {{{0.038f, 0.610f, -0.878f},
              {0.088f, 0.622f, -0.868f},
              {0.124f, 0.660f, -0.792f},
              {0.160f, 0.674f, -0.690f},
              {0.174f, 0.671f, -0.560f},
              {0.172f, 0.655f, -0.420f},
              {0.158f, 0.622f, -0.300f},
              {0.142f, 0.580f, -0.238f},
              {0.136f, 0.550f, -0.224f}}},
            {{{0.040f, 0.590f, -0.882f},
              {0.092f, 0.596f, -0.872f},
              {0.134f, 0.612f, -0.794f},
              {0.174f, 0.614f, -0.690f},
              {0.192f, 0.605f, -0.560f},
              {0.190f, 0.588f, -0.420f},
              {0.174f, 0.562f, -0.300f},
              {0.154f, 0.538f, -0.238f},
              {0.142f, 0.525f, -0.222f}}},
            {{{0.040f, 0.566f, -0.880f},
              {0.090f, 0.566f, -0.870f},
              {0.134f, 0.555f, -0.794f},
              {0.178f, 0.538f, -0.690f},
              {0.198f, 0.518f, -0.560f},
              {0.198f, 0.498f, -0.420f},
              {0.182f, 0.484f, -0.300f},
              {0.162f, 0.484f, -0.236f},
              {0.148f, 0.492f, -0.218f}}},
            {{{0.038f, 0.550f, -0.874f},
              {0.084f, 0.545f, -0.864f},
              {0.126f, 0.518f, -0.792f},
              {0.172f, 0.486f, -0.690f},
              {0.192f, 0.458f, -0.560f},
              {0.193f, 0.436f, -0.420f},
              {0.180f, 0.430f, -0.300f},
              {0.164f, 0.446f, -0.234f},
              {0.150f, 0.470f, -0.216f}},
             true},
            {{{0.030f, 0.545f, -0.868f},
              {0.064f, 0.538f, -0.858f},
              {0.100f, 0.508f, -0.790f},
              {0.146f, 0.474f, -0.690f},
              {0.164f, 0.444f, -0.560f},
              {0.166f, 0.422f, -0.420f},
              {0.154f, 0.418f, -0.300f},
              {0.138f, 0.438f, -0.236f},
              {0.128f, 0.466f, -0.222f}}}};
        const Skin cowl = skinOf(lines);
        addBothSides(m_body, [&](MeshDraft& side) {
            cowl.addTo(side, m_cycle.skin(22, 3, {Finish::PAINT}));
            if (!m_isNear) {
                return;
            }
            std::vector<Vec3> bead;
            for (const float along : evenly(0.6f, 7.6f, m_cycle.pieces(22, 8))) {
                bead.push_back(cowl.at(4.0f, along).m_position);
            }
            side.addTube(bead, 0.0036f, m_cycle.pieces(8, 4), {Finish::BRIGHT});
            for (const float up : {0.0f, 0.020f, 0.040f}) {
                const Vec3 slot = cowl.at(3.0f, 6.0f).m_position + Vec3{-0.004f, up - 0.012f, 0.014f - 0.10f * up};
                side.addBox(
                    slot,
                    {0.0060f, 0.0045f, 0.032f},
                    0.003f,
                    1,
                    {Finish::TRIM},
                    Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, -0.24f));
            }
            const Vec3 catches = cowl.at(1.0f, 6.4f).m_position;
            addRod(side, catches - LEFT * 0.010f, catches + LEFT * 0.004f, {0.008f, 0.007f}, 12, metal(Metal::STEEL));
        });
    }

    void addTail() {
        const Quat lean = Quat::fromAxisAngle(LEFT, 0.70f);
        const Vec3 lamp = m_plan.m_tailLamp;
        addLampPod(m_body, lamp, lean, {0.046f, 0.040f, 0.034f}, m_cycle, tailLampOf(m_cycle), {Finish::BRIGHT});
        if (!m_isFar) {
            const std::vector<SkinLine> flap{
                {{{0.0f, 0.362f, -0.962f}, {0.0f, 0.450f, -0.918f}, {0.0f, 0.530f, -0.862f}, {0.0f, 0.590f, -0.790f}}},
                {{{0.046f, 0.364f, -0.960f},
                  {0.054f, 0.450f, -0.914f},
                  {0.060f, 0.528f, -0.856f},
                  {0.066f, 0.586f, -0.786f}}},
                {{{0.066f, 0.376f, -0.948f},
                  {0.076f, 0.452f, -0.898f},
                  {0.084f, 0.520f, -0.836f},
                  {0.090f, 0.570f, -0.770f}}}};
            addBothSides(
                m_body, [&](MeshDraft& side) { skinOf(flap).addTo(side, m_cycle.skin(8, 2, {Finish::TRIM}, 0.004f)); });
        }
        const std::array rail{
            m_cycle.at(0.092f, 0.716f, -0.470f),
            m_cycle.at(0.136f, 0.738f, -0.520f),
            m_cycle.at(0.146f, 0.766f, -0.640f),
            m_cycle.at(0.128f, 0.794f, -0.780f),
            m_cycle.at(0.080f, 0.810f, -0.856f),
            m_cycle.at(0.0f, 0.814f, -0.876f)};
        addBothSides(m_body, [&](MeshDraft& side) {
            side.addTube(smoothLine(rail, m_cycle.pieces(5, 1)), 0.0085f, m_cycle.pieces(10, 3), {Finish::BRIGHT});
            if (m_cycle.m_detail.m_hasRods) {
                addRod(
                    side,
                    m_cycle.at(0.118f, 0.797f, -0.800f),
                    m_cycle.at(0.060f, 0.690f, -0.770f),
                    {0.007f, 0.007f},
                    m_cycle.pieces(8, 3),
                    {Finish::BRIGHT});
            }
        });
    }

    /// The saddle, which is the lid of the room beneath it.
    void addSaddle() {
        const std::vector<SkinLine> lines{
            {{{0.000f, 0.800f, -0.846f},
              {0.0f, 0.806f, -0.842f},
              {0.0f, 0.830f, -0.812f},
              {0.0f, 0.842f, -0.740f},
              {0.0f, 0.838f, -0.620f},
              {0.0f, 0.812f, -0.500f},
              {0.0f, 0.794f, -0.380f},
              {0.0f, 0.790f, -0.250f},
              {0.0f, 0.798f, -0.140f},
              {0.0f, 0.796f, -0.070f},
              {0.0f, 0.770f, -0.032f},
              {0.000f, 0.758f, -0.026f}}},
            {{{0.000f, 0.799f, -0.846f},
              {0.030f, 0.805f, -0.840f},
              {0.066f, 0.827f, -0.808f},
              {0.092f, 0.836f, -0.740f},
              {0.104f, 0.831f, -0.620f},
              {0.108f, 0.806f, -0.500f},
              {0.106f, 0.788f, -0.380f},
              {0.096f, 0.784f, -0.250f},
              {0.072f, 0.791f, -0.140f},
              {0.046f, 0.789f, -0.072f},
              {0.018f, 0.768f, -0.035f},
              {0.000f, 0.752f, -0.026f}}},
            {{{0.000f, 0.786f, -0.845f},
              {0.042f, 0.790f, -0.838f},
              {0.090f, 0.804f, -0.804f},
              {0.122f, 0.808f, -0.740f},
              {0.138f, 0.800f, -0.620f},
              {0.146f, 0.778f, -0.500f},
              {0.144f, 0.762f, -0.380f},
              {0.128f, 0.758f, -0.250f},
              {0.098f, 0.763f, -0.140f},
              {0.064f, 0.763f, -0.072f},
              {0.026f, 0.752f, -0.034f},
              {0.000f, 0.742f, -0.025f}}},
            {{{0.000f, 0.766f, -0.842f},
              {0.044f, 0.766f, -0.834f},
              {0.092f, 0.762f, -0.802f},
              {0.126f, 0.758f, -0.740f},
              {0.142f, 0.750f, -0.620f},
              {0.150f, 0.734f, -0.500f},
              {0.148f, 0.722f, -0.380f},
              {0.132f, 0.714f, -0.250f},
              {0.102f, 0.712f, -0.140f},
              {0.068f, 0.716f, -0.076f},
              {0.028f, 0.724f, -0.042f},
              {0.000f, 0.727f, -0.032f}},
             true},
            {{{0.000f, 0.752f, -0.808f},
              {0.0f, 0.750f, -0.800f},
              {0.0f, 0.742f, -0.780f},
              {0.0f, 0.734f, -0.730f},
              {0.0f, 0.728f, -0.620f},
              {0.0f, 0.716f, -0.500f},
              {0.0f, 0.706f, -0.380f},
              {0.0f, 0.700f, -0.250f},
              {0.0f, 0.700f, -0.140f},
              {0.0f, 0.704f, -0.090f},
              {0.0f, 0.714f, -0.060f},
              {0.000f, 0.720f, -0.050f}}}};
        const Skin saddle = skinOf(lines);
        MeshDraft& lid = m_cycle[Part::BOOT];
        addBothSides(lid, [&](MeshDraft& side) {
            saddle.addTo(side, m_cycle.skin(26, 4, {Finish::SEAT}));
            if (!m_isNear) {
                return;
            }
            std::vector<Vec3> piping;
            for (const float along : evenly(0.0f, 11.0f, m_cycle.pieces(34, 8))) {
                const SheetPoint point = saddle.at(2.0f, along);
                piping.push_back(point.m_position - point.m_normal * 0.0005f);
            }
            side.addTube(piping, 0.0026f, m_cycle.pieces(6, 3), {Finish::SEAT}, 0.7f);
            const ShellMesh strap{.m_columns = 2, .m_rows = m_cycle.pieces(14, 4), .m_outside = {Finish::TRIM}};
            addShell(side, strap, [&](float across, float down) {
                const SheetPoint point = saddle.at(2.9f * down, std::lerp(5.11f, 4.88f, across));
                return point.m_position + point.m_normal * 0.0022f;
            });
            const SheetPoint knob = saddle.at(2.72f, 4.995f);
            addRod(
                side,
                knob.m_position - knob.m_normal * 0.006f,
                knob.m_position + knob.m_normal * 0.008f,
                {0.011f, 0.010f},
                12,
                {Finish::BRIGHT});
        });
    }

    /// The painted cover of the handlebars, with the lamp and the instruments.
    void addHeadset() {
        MeshDraft& steered = m_cycle[Part::STEERING_WHEEL];
        const Vec3 way = gripDirection(m_cycle.m_recipe.m_handlebars);
        const Vec3 tip = m_cycle.m_frame.m_cycle.m_grip - way * 0.066f;
        struct Ring {
            float m_across;
            float m_up;
            float m_along;
            float m_high;
            float m_deep;
            /// How much of the way to the grip it is.
            float m_share;
        };
        const std::array rings{
            Ring{0.0f, 1.036f, 0.268f, 0.064f, 0.104f, 0.0f},
            Ring{0.050f, 1.036f, 0.262f, 0.062f, 0.098f, 0.0f},
            Ring{0.100f, 1.037f, 0.244f, 0.052f, 0.084f, 0.05f},
            Ring{0.150f, 1.039f, 0.222f, 0.043f, 0.062f, 0.40f},
            Ring{0.190f, 1.042f, 0.200f, 0.036f, 0.046f, 0.80f},
            Ring{0.219f, 1.045f, 0.176f, 0.029f, 0.034f, 1.0f}};
        constexpr std::size_t AROUND = 12;
        std::vector<SkinLine> lines;
        for (const Ring& ring : rings) {
            const Vec3 usual = m_cycle.m_space.onHead({ring.m_across, ring.m_up, ring.m_along});
            const Vec3 middle = lerp(usual, tip, ring.m_share * ring.m_share);
            SkinLine line;
            for (const float turn :
                 evenly(-0.75f * std::numbers::pi_v<float>, -2.75f * std::numbers::pi_v<float>, AROUND)) {
                line.m_points.push_back(
                    middle + Vec3{0.0f, ring.m_high * std::sin(turn), ring.m_deep * std::cos(turn)});
            }
            lines.push_back(std::move(line));
        }
        const Skin cover(std::move(lines));
        addBothSides(steered, [&](MeshDraft& side) { cover.addTo(side, m_cycle.skin(26, 2, {Finish::PAINT})); });
        addRod(
            steered,
            m_cycle.onHead(0.0f, -0.040f, 0.0f),
            m_cycle.onHead(0.0f, 0.080f, 0.0f),
            {0.052f, 0.060f},
            m_cycle.pieces(18, 4),
            {Finish::TRIM});
        if (m_plan.m_lampSteers) {
            addLampPod(
                steered,
                m_plan.m_headLamp + Vec3{0.0f, 0.0f, 0.046f},
                lookingAhead(),
                {0.070f, 0.070f, 0.085f},
                m_cycle,
                headLampOf(m_cycle),
                {Finish::BRIGHT});
        }
        if (!m_isNear) {
            return;
        }
        const Quat lean = Quat::fromAxisAngle(LEFT, 1.12f);
        const Vec3 dash = m_cycle.m_space.onHead({0.0f, 1.088f, 0.200f});
        steered.addBox(dash, {0.070f, 0.038f, 0.012f}, 0.010f, m_cycle.pieces(3, 1), {Finish::TRIM}, lean);
        addPane(steered, {dash - rotate(lean, {0.0f, 0.0f, 0.0125f}), lean}, 0.058f, 0.028f, {Finish::SCREEN});
    }

    void addScreen() {
        const Windshield kind = m_cycle.m_recipe.m_windshield;
        if (kind == Windshield::NONE) {
            return;
        }
        const bool isTall = kind == Windshield::TALL;
        const float top = isTall ? 1.450f : 1.215f;
        const float wide = isTall ? 0.185f : 0.120f;
        const Outline pane{
            {-0.40f * wide, top, 0.05f},
            {-0.88f * wide, top - 0.040f, 0.06f},
            {-wide, std::lerp(1.085f, top, 0.45f), 0.06f},
            {-0.72f * wide, 1.085f, 0.04f},
            {0.72f * wide, 1.085f, 0.04f},
            {wide, std::lerp(1.085f, top, 0.45f), 0.06f},
            {0.88f * wide, top - 0.040f, 0.06f},
            {0.40f * wide, top, 0.05f}};
        const auto place = [&](const Vec2& at) {
            const float along = 0.372f - 0.30f * (at.y - 1.085f) - 2.0f * at.x * at.x;
            return m_cycle.m_space.onHead({-at.x, at.y, along});
        };
        CutoutMesh clear = m_cycle.cutout({Finish::GLASS}, 0.003f, 0.0f);
        clear.m_inside = {Finish::GLASS};
        PartDraft& part = m_cycle.m_parts[Part::STEERING_WHEEL];
        addCutout(part.m_glass, pane, {}, clear, place);
        if (m_isFar) {
            return;
        }
        addBothSides(part.m_solid, [&](MeshDraft& side) {
            const Vec3 bolt = place({-0.062f, 1.105f});
            const Vec3 foot = m_cycle.m_space.onHead({0.060f, 1.066f, 0.320f});
            addRod(
                side,
                foot,
                bolt + Vec3{0.0f, 0.0f, 0.004f},
                {0.0055f, 0.0055f},
                m_cycle.pieces(8, 3),
                {Finish::BRIGHT});
            addBolt(
                side,
                m_cycle.m_detail,
                bolt + Vec3{0.0f, 0.0f, 0.001f},
                normalize(Vec3{0.0f, 0.3f, 1.0f}),
                0.008f,
                metal(Metal::BLACK));
        });
    }

    void addFront() {
        const Vec3 axle = m_cycle.m_frame.wheelMiddle(0, true);
        const Vec3& axis = m_cycle.m_frame.m_cycle.m_headAxis;
        const float across = 0.5f * m_cycle.m_frame.frontAxle().m_tyreWidth + 0.022f;
        addFork(
            m_cycle,
            {.m_across = across,
             .m_ahead = 0.0f,
             .m_upperRadius = 0.0180f,
             .m_lowerRadius = 0.0155f,
             .m_top = -0.300f,
             .m_upperEnd = -0.405f,
             .m_yokes = {-0.325f, -0.375f},
             .m_yoke = metal(Metal::BLACK)});
        addCaliper(
            m_cycle.m_frontHub,
            axle,
            {.m_across = discPlace(m_cycle.m_frame),
             .m_radius = DISC_RADIUS,
             .m_angle = -1.30f,
             .m_mount = Vec3{across, axle.y, axle.z} + axis * 0.070f},
            m_cycle);
        addRod(
            m_body,
            m_cycle.onHead(0.0f, -0.34f, 0.0f),
            m_cycle.onHead(0.0f, 0.0f, 0.0f),
            {0.030f, 0.030f},
            m_cycle.pieces(12, 4),
            metal(Metal::BLACK));
        const float size = m_cycle.m_frame.frontAxle().m_wheelRadius / 0.236f;
        const float wide = (across + 0.024f) / 0.106f;
        std::vector<SkinLine> guard{
            {{{0.0f, 0.330f, -0.165f},
              {0.0f, 0.352f, -0.085f},
              {0.0f, 0.334f, 0.015f},
              {0.0f, 0.278f, 0.105f},
              {0.0f, 0.205f, 0.172f},
              {0.0f, 0.150f, 0.205f}}},
            {{{0.050f, 0.326f, -0.165f},
              {0.058f, 0.347f, -0.085f},
              {0.058f, 0.328f, 0.013f},
              {0.054f, 0.272f, 0.101f},
              {0.044f, 0.200f, 0.168f},
              {0.026f, 0.148f, 0.202f}}},
            {{{0.090f, 0.288f, -0.165f},
              {0.099f, 0.304f, -0.085f},
              {0.100f, 0.284f, 0.005f},
              {0.092f, 0.234f, 0.090f},
              {0.074f, 0.172f, 0.156f},
              {0.044f, 0.138f, 0.192f}}},
            {{{0.098f, 0.190f, -0.160f},
              {0.106f, 0.196f, -0.085f},
              {0.106f, 0.190f, 0.0f},
              {0.098f, 0.166f, 0.080f},
              {0.079f, 0.136f, 0.146f},
              {0.047f, 0.124f, 0.186f}}}};
        for (SkinLine& line : guard) {
            for (Vec3& point : line.m_points) {
                point = axle + Vec3{point.x * wide, point.y * size, point.z * size};
            }
        }
        addBothSides(m_cycle.m_frontHub, [&](MeshDraft& side) {
            Skin(guard).addTo(side, m_cycle.skin(20, 3, {Finish::PAINT}, 0.004f));
            const float up = dot(axle - m_cycle.m_frame.m_cycle.m_head, axis) + 0.245f * size;
            const Vec3 leg = m_cycle.onHead(across, up, 0.0f);
            if (!m_isFar) {
                const Vec3 wall = axle + Vec3{0.106f * wide + 0.004f, 0.205f * size, -0.100f * size};
                addRod(side, leg, wall, {0.010f, 0.010f}, m_cycle.pieces(10, 4), metal(Metal::BLACK));
            }
        });
    }

    /// The engine, which swings along with the rear wheel.
    void addEngine() {
        MeshDraft& hub = m_cycle.m_rearHub;
        const Dress alloy = metal(Metal::ALUMINIUM);
        const float side = 0.5f * (m_cycle.m_frame.m_axles[1].m_tyreWidth - 0.130f);
        const Outline casing{
            {-0.290f, 0.300f, 0.03f},
            {-0.330f, 0.352f, 0.03f},
            {-0.440f, 0.350f, 0.05f},
            {-0.560f, 0.312f, 0.05f},
            {-0.690f, 0.304f, 0.05f},
            {-0.768f, 0.262f, 0.04f},
            {-0.772f, 0.200f, 0.04f},
            {-0.710f, 0.158f, 0.05f},
            {-0.600f, 0.160f, 0.05f},
            {-0.470f, 0.196f, 0.05f},
            {-0.330f, 0.214f, 0.03f},
            {-0.288f, 0.246f, 0.03f}};
        const auto shrunk = [](Outline outline, float size, float along, float up) {
            for (Corner& corner : outline) {
                corner.m_along = std::lerp(along, corner.m_along, size);
                corner.m_up = std::lerp(up, corner.m_up, size);
            }
            return outline;
        };
        const auto addCasing = [&](const Outline& outline, float face, float thick, float bevel) {
            CutoutMesh mesh = m_cycle.cutout(alloy, thick, bevel);
            mesh.m_inside = alloy;
            addCutout(hub, outline, {}, mesh, [&](const Vec2& place) {
                const Vec3 at = m_cycle.at(0.0f, place.y, place.x);
                return Vec3{face + side, at.y, at.z};
            });
        };
        addCasing(casing, 0.128f, 0.046f, 0.010f);
        addCasing(shrunk(casing, 0.86f, -0.560f, 0.250f), 0.143f, 0.020f, 0.007f);
        const std::array crankcase{
            PodCut{{0.020f, 0.292f, -0.420f}, 0.070f, 0.070f, 0.066f, 3.6f},
            PodCut{{0.0f, 0.300f, -0.330f}, 0.105f, 0.072f, 0.076f, 3.6f},
            PodCut{{0.0f, 0.312f, -0.230f}, 0.088f, 0.066f, 0.070f, 3.6f},
            PodCut{{0.0f, 0.320f, -0.150f}, 0.060f, 0.045f, 0.045f, 3.6f}};
        m_cycle.body(crankcase, 0.010f).addTo(hub, m_cycle.pod(8, 16, {Finish::ENGINE}));
        const Vec3 axle = m_cycle.m_frame.wheelMiddle(1, true);
        const auto beside = [&](float up, float along, float out) {
            const Vec3 at = m_cycle.at(0.0f, up, along);
            return Vec3{0.143f + side + out, at.y, at.z};
        };
        if (m_isNear) {
            const std::array cover{
                LathePoint{0.056f, -0.006f},
                LathePoint{0.056f, 0.006f},
                LathePoint{0.052f, 0.010f},
                LathePoint{0.040f, 0.010f},
                LathePoint{0.036f, 0.007f},
                LathePoint{0.0f, 0.007f}};
            hub.addLathe(beside(0.232f, -0.690f, 0.0f), LEFT, cover, m_cycle.pieces(32, 10), {Finish::BRIGHT});
            hub.addLathe(beside(0.278f, -0.372f, 0.0f), LEFT, cover, m_cycle.pieces(32, 10), alloy);
            const std::array rib{
                beside(0.322f, -0.350f, 0.002f),
                beside(0.312f, -0.450f, 0.004f),
                beside(0.282f, -0.560f, 0.004f),
                beside(0.276f, -0.650f, 0.002f)};
            hub.addTube(smoothLine(rib, m_cycle.pieces(4, 2)), 0.0085f, m_cycle.pieces(10, 4), alloy);
            const Vec3 middle = beside(0.250f, -0.560f, -0.018f);
            for (std::size_t corner = 0; corner + 1 < casing.size(); corner += 2) {
                const Vec3 from = beside(casing[corner].m_up, casing[corner].m_along, -0.018f);
                const Vec3 to = beside(casing[corner + 1].m_up, casing[corner + 1].m_along, -0.018f);
                addBolt(hub, m_cycle.m_detail, lerp(middle, lerp(from, to, 0.5f), 0.92f), LEFT, 0.0065f);
            }
            for (std::size_t fin = 0; fin < 4; ++fin) {
                const float up = 0.232f - 0.011f * static_cast<float>(fin);
                hub.addBox(m_cycle.at(0.066f, up, -0.340f), {0.052f, 0.0025f, 0.070f}, 0.0f, 0, {Finish::ENGINE});
            }
            const std::array filter{
                PodCut{{0.112f, 0.376f, -0.690f}, 0.026f, 0.034f, 0.026f, 4.0f},
                PodCut{{0.112f, 0.378f, -0.600f}, 0.032f, 0.048f, 0.040f, 4.0f},
                PodCut{{0.112f, 0.392f, -0.450f}, 0.032f, 0.054f, 0.046f, 4.0f}};
            m_cycle.body(filter, 0.012f).addTo(hub, m_cycle.pod(4, 16, {Finish::TRIM}));
            addCable(
                hub,
                m_cycle.m_detail,
                {m_cycle.at(0.112f, 0.395f, -0.460f),
                 m_cycle.at(0.090f, 0.395f, -0.380f),
                 m_cycle.at(0.030f, 0.350f, -0.320f)},
                0.019f,
                {Finish::RUBBER});
        }
        addRod(
            hub,
            axle - LEFT * (0.110f + side),
            axle + LEFT * (0.110f + side),
            {0.014f, 0.014f},
            m_cycle.pieces(12, 4),
            {Finish::STEEL});
        const float right = 0.098f + side;
        addRod(
            hub,
            m_cycle.at(-0.080f, 0.290f, -0.360f),
            Vec3{-right, axle.y, axle.z},
            {0.020f, 0.017f},
            m_cycle.pieces(12, 4),
            alloy);
        addExhausts(
            hub,
            m_cycle,
            m_plan,
            0.92f,
            {{-0.020f, 0.262f, -0.180f}, {-0.070f, 0.215f, -0.230f}, {-0.112f, 0.205f, -0.330f}});
        addBothSides(m_body, [&](MeshDraft& draft) {
            const float out = 0.104f + side;
            const Vec3 top = m_cycle.at(0.0f, 0.560f, -0.690f);
            addDamper(draft, {out, top.y, top.z}, {out, axle.y + 0.050f, axle.z - 0.020f}, m_cycle);
            if (m_isNear) {
                addRod(
                    draft,
                    {out - 0.030f, top.y, top.z},
                    {out + 0.016f, top.y, top.z},
                    {0.009f, 0.009f},
                    10,
                    metal(Metal::BLACK));
            }
        });
        addRod(
            m_body,
            m_cycle.at(-0.110f, 0.330f, -0.165f),
            m_cycle.at(0.110f, 0.330f, -0.165f),
            {0.016f, 0.016f},
            m_cycle.pieces(12, 4),
            metal(Metal::BLACK));
        if (m_isNear) {
            addBothSides(hub, [&](MeshDraft& draft) {
                const std::array leg{
                    m_cycle.at(0.062f, 0.242f, -0.300f),
                    m_cycle.at(0.096f, 0.186f, -0.360f),
                    m_cycle.at(0.118f, 0.158f, -0.470f),
                    m_cycle.at(0.140f, 0.150f, -0.520f)};
                draft.addTube(
                    smoothLine(leg, m_cycle.pieces(4, 2)), 0.0100f, m_cycle.pieces(10, 4), metal(Metal::BLACK));
            });
            addRod(
                hub,
                m_cycle.at(-0.100f, 0.180f, -0.375f),
                m_cycle.at(0.100f, 0.180f, -0.375f),
                {0.009f, 0.009f},
                m_cycle.pieces(10, 4),
                metal(Metal::BLACK));
        }
    }

    CycleDraft& m_cycle;
    const CyclePlan& m_plan;
    MeshDraft& m_body;
    Shield m_shield;
    bool m_isNear = true;
    bool m_isFar = false;
};

}  // namespace

void addScooter(CycleDraft& cycle, const CyclePlan& plan) {
    Scooter(cycle, plan).build();
}

}  // namespace MakersDozen::Vehicles
