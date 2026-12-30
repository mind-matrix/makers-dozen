#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "BoatBodies.h"
#include "Moulding.h"
#include "Pod.h"
#include "Topsides.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr Dress DECK = own(0xB9BCBC);

/// Builds an inflatable boat with a hard bottom.
class InflatableBoat final {
public:
    explicit InflatableBoat(BoatDraft& boat) :
            m_boat(boat),
            m_plan(boat.m_plan),
            m_hull(boat.m_plan.m_hull),
            m_body(boat[Part::BODY]),
            m_isNear(boat.m_detail.m_hasMarks),
            m_radius((boat.m_plan.m_frame.m_halfWidth - boat.m_plan.m_hull.sheer(0.4f).x) / 1.75f) {
    }

    void build() {
        m_hull.addSides(
            m_body, {.m_along = m_boat.pieces(24, 7), .m_around = m_boat.pieces(6, 2), .m_dress = GEL_COAT});
        m_hull.addStem(m_body, m_boat.pieces(6, 2), GEL_COAT);
        addTransom();
        addTubes();
        addFloorBoards();
        addSeats();
        addConsole();
        addOutboard(m_boat);
        const Vec3 foot = tubeAt(0.30f) + UP * (0.92f * m_radius);
        addCanopy(m_boat, {.m_foot = foot, .m_height = m_plan.m_floor + 1.86f, .m_front = 0.55f, .m_rear = -1.15f});
        if (m_isNear) {
            addTubeFittings();
        }
    }

private:
    /// The middle of the left tube at the share `along` of its length.
    [[nodiscard]] Vec3 tubeAt(float along) const {
        const float tail = m_hull.sheer(0.0f).z - 0.42f;
        const float hull = std::clamp((along - 0.10f) / 0.90f, 0.0f, 1.0f);
        const Vec3 sheer = m_hull.sheer(hull);
        const float aside = sheer.x + 0.75f * m_radius * std::min(sheer.x / 0.30f, 1.0f);
        const float place = along < 0.10f ? std::lerp(tail, sheer.z, along / 0.10f) : sheer.z;
        return {hull >= 1.0f ? 0.0f : aside, sheer.y + 0.35f * m_radius, place};
    }

    [[nodiscard]] float radiusAt(float along) const {
        const float cone = std::clamp(along / 0.13f, 0.0f, 1.0f);
        return m_radius * std::lerp(0.42f, 1.0f, std::sqrt(cone * (2.0f - cone)));
    }

    void addTubes() {
        std::vector<float> places = evenly(0.0f, 1.0f, m_boat.pieces(42, 7));
        for (float& along : places) {
            along = std::lerp(along, 0.5f - 0.5f * std::cos(std::numbers::pi_v<float> * along), 0.7f);
        }
        std::vector<Vec3> line;
        std::vector<float> radii;
        for (const float along : places) {
            line.push_back(tubeAt(along));
            radii.push_back(radiusAt(along));
        }
        const std::size_t half = line.size() - 1;
        for (std::size_t index = half; index-- > 0;) {
            line.push_back(mirrored(line[index]));
            radii.push_back(radii[index]);
        }
        const std::size_t around = m_boat.pieces(30, 6);
        m_body.addTube(line, radii, around, {Finish::PAINT});
        if (!m_boat.m_detail.m_hasRods) {
            return;
        }
        for (const float side : {1.0f, -1.0f}) {
            const Vec3 end = tubeAt(0.0f) * Vec3{side, 1.0f, 1.0f};
            const float radius = radiusAt(0.0f);
            const std::array cap{
                LathePoint{0.0f, -0.030f},
                LathePoint{0.55f * radius, -0.026f},
                LathePoint{1.02f * radius, 0.006f},
                LathePoint{1.02f * radius, 0.045f}};
            m_body.addLathe(end, {0.0f, 0.0f, 1.0f}, cap, around, {Finish::CARGO});
        }
        if (m_boat.m_detail.m_isFar) {
            return;
        }
        const auto strip = [&](float angle, float wide, float thick, Dress dress, float first) {
            std::vector<Vec3> band;
            for (const float along : places) {
                if (along < first) {
                    continue;
                }
                const Vec3 middle = tubeAt(along);
                const Vec3 ahead = tubeAt(std::min(along + 0.02f, 1.0f)) - tubeAt(std::max(along - 0.02f, 0.0f));
                const Vec3 out = along >= 1.0f ? AHEAD : normalize(cross(UP, ahead));
                band.push_back(middle + (out * std::cos(angle) + UP * std::sin(angle)) * (radiusAt(along) - 0.004f));
            }
            for (std::size_t index = band.size() - 1; index-- > 0;) {
                band.push_back(mirrored(band[index]));
            }
            const std::array profile{
                Vec2{0.0f, -wide}, Vec2{thick, -0.7f * wide}, Vec2{thick, 0.7f * wide}, Vec2{0.0f, wide}};
            addMoulding(m_body, band, profile, dress);
        };
        strip(0.0f, 0.040f, 0.026f, {Finish::CARGO}, 0.10f);
        if (m_isNear) {
            strip(-0.42f, 0.014f, 0.014f, {Finish::CARGO}, 0.10f);
        }
    }

    void addTransom() {
        const float stern = m_hull.sheer(0.0f).z;
        const float top = m_plan.m_motor.y - 0.02f;
        const Vec3 corner = m_hull.sheer(0.0f);
        const Vec3 chine = m_hull.at(0.0f, 0.5f);
        const Vec3 keel = m_hull.at(0.0f, 1.0f);
        const Outline board{
            {0.0f, keel.y, 0.0f},
            {chine.x, chine.y, 0.0f},
            {corner.x + 0.03f, corner.y, 0.0f},
            {corner.x + 0.03f, top + 0.09f, 0.03f},
            {0.30f, top + 0.09f, 0.04f},
            {0.24f, top, 0.04f},
            {-0.24f, top, 0.04f},
            {-0.30f, top + 0.09f, 0.04f},
            {-corner.x - 0.03f, top + 0.09f, 0.03f},
            {-corner.x - 0.03f, corner.y, 0.0f},
            {-chine.x, chine.y, 0.0f}};
        CutoutMesh mesh = cutoutMesh(m_boat.m_detail, GEL_COAT, 0.050f, 0.006f);
        mesh.m_cell = 0.5f;
        mesh.m_thickness = 0.050f;
        mesh.m_inside = GEL_COAT;
        mesh.m_hasBack = true;
        addCutout(m_body, board, {}, mesh, [&](const Vec2& at) { return Vec3{-at.x, at.y, stern}; });
        if (!m_boat.m_detail.m_hasRods) {
            return;
        }
        m_body.addBox(
            {0.0f, top - 0.13f, stern - 0.006f},
            {0.16f, 0.13f, 0.010f},
            0.004f,
            std::min<std::size_t>(m_boat.m_detail.m_edgeSteps, 1),
            {Finish::TRIM});
    }

    void addFloorBoards() {
        Outline outline;
        std::vector<Vec3> top;
        std::vector<Vec3> foot;
        const float height = m_plan.m_floor;
        const float inside = m_hull.sheer(0.4f).y;
        for (const float along : evenly(0.0f, 0.92f, m_boat.pieces(12, 5))) {
            const Vec3 edge = m_hull.sheer(along);
            const Vec2 at = m_hull.within({edge.x, edge.z}, height, m_plan.m_shell);
            top.push_back({edge.x - 0.01f, std::max(edge.y, inside), edge.z});
            foot.push_back({at.x, height, at.y});
            if (outline.empty() || length(foot.back() - foot[foot.size() - 2]) > 1.0e-3f) {
                outline.push_back({at.x, at.y, 0.0f});
            }
        }
        for (std::size_t corner = outline.size(); corner-- > 0;) {
            outline.push_back({-outline[corner].m_along, outline[corner].m_up, 0.0f});
        }
        addFloor(m_boat, m_body, outline, height, m_boat.m_recipe.m_deck == Deck::TEAK ? wood(Wood::TEAK) : DECK);
        addBothSides(m_body, [&](MeshDraft& side) { side.addStrip(top, foot, {-1.0f, 0.0f, 0.0f}, GEL_COAT, 0.7f); });
    }

    void addSeats() {
        const float floor = m_plan.m_floor;
        const float place = m_plan.m_frame.m_boat.m_crew.z;
        const float high = 0.44f;
        m_body.addBox(
            {0.0f, floor + 0.5f * (high - 0.10f), place - 0.02f},
            {0.24f, 0.5f * (high - 0.10f), 0.32f},
            0.03f,
            m_boat.m_detail.m_edgeSteps,
            GEL_COAT);
        addCushion(m_boat, {0.0f, floor + high - 0.055f, place - 0.02f}, {0.255f, 0.060f, 0.335f});
        addCushion(
            m_boat,
            {0.0f, floor + high + 0.13f, place - 0.34f},
            {0.245f, 0.17f, 0.045f},
            Quat::fromAxisAngle(LEFT, -0.12f));
        if (m_isNear) {
            const float edge = place - 0.40f;
            addRail(
                m_boat,
                m_body,
                {{0.20f, floor + 0.30f, edge + 0.06f},
                 {0.20f, floor + 0.62f, edge - 0.03f},
                 {0.14f, floor + 0.79f, edge - 0.04f},
                 {-0.14f, floor + 0.79f, edge - 0.04f},
                 {-0.20f, floor + 0.62f, edge - 0.03f},
                 {-0.20f, floor + 0.30f, edge + 0.06f}});
        }
        const float bow = m_hull.sheer(0.80f).z;
        const float half = m_hull.sheer(0.80f).x + 0.02f;
        const Outline step{
            {half + 0.05f, bow - 0.30f, 0.03f},
            {half, bow, 0.03f},
            {0.16f, bow + 0.36f, 0.06f},
            {-0.16f, bow + 0.36f, 0.06f},
            {-half, bow, 0.03f},
            {-half - 0.05f, bow - 0.30f, 0.03f}};
        const auto heldAt = [&](float height) {
            Outline held = step;
            for (Corner& corner : held) {
                const Vec2 at = m_hull.within({corner.m_along, corner.m_up}, height, m_plan.m_shell);
                corner.m_along = at.x;
                corner.m_up = at.y;
            }
            return held;
        };
        addSkirt(m_body, step, floor + 0.28f, heldAt(floor), floor, GEL_COAT);
        Outline pad = step;
        for (Corner& corner : pad) {
            corner.m_along *= 0.92f;
            corner.m_up = bow + 0.92f * (corner.m_up - bow);
        }
        addSlab(m_body, m_boat.m_detail, pad, floor + 0.34f, 0.07f, {Finish::SEAT}, 0.018f);
    }

    void addConsole() {
        const Vec3& helm = m_plan.m_helm;
        const float floor = m_plan.m_floor;
        const float front = helm.z + 0.46f;
        const auto cut = [&](float up, float wide, float rear, float ahead) {
            const float middle = 0.5f * (rear + ahead);
            return PodCut{{0.0f, floor + up, middle}, wide, middle - rear, ahead - middle, 5.0f};
        };
        const std::array body{
            cut(0.0f, 0.245f, helm.z + 0.16f, front + 0.05f),
            cut(0.35f, 0.265f, helm.z + 0.13f, front + 0.03f),
            cut(0.66f, 0.275f, helm.z + 0.08f, front),
            cut(0.82f, 0.265f, helm.z + 0.13f, front - 0.04f),
            cut(0.90f, 0.235f, helm.z + 0.20f, front - 0.08f)};
        Pod(body, 0.004f)
            .addTo(m_body, {.m_along = m_boat.pieces(14, 4), .m_around = m_boat.pieces(28, 8), .m_dress = GEL_COAT});
        addHelm(m_boat, 0.165f, {Finish::TRIM});
        const float top = floor + 0.86f;
        ScreenPlan screen;
        screen.m_foot = {
            {0.0f, top - 0.02f, front - 0.09f},
            {0.14f, top - 0.02f, front - 0.11f},
            {0.215f, top - 0.04f, front - 0.19f},
            {0.235f, top - 0.05f, helm.z + 0.20f}};
        screen.m_top = {
            {0.0f, top + 0.33f, front - 0.23f},
            {0.13f, top + 0.31f, front - 0.25f},
            {0.200f, top + 0.23f, front - 0.28f},
            {0.240f, top + 0.04f, helm.z + 0.19f}};
        screen.m_posts = {1, 3};
        addWindscreen(m_boat, screen, {Finish::BRIGHT});
        if (!m_isNear) {
            return;
        }
        const Quat tilt = Quat::fromAxisAngle(LEFT, 0.62f);
        const Vec3 face{0.0f, floor + 0.858f, helm.z + 0.137f};
        m_body.addBox(
            face + rotate(tilt, {0.0f, 0.0f, 0.036f}), {0.128f, 0.060f, 0.035f}, 0.008f, 1, {Finish::TRIM}, tilt);
        const Seating dash{face, tilt};
        addPane(m_body, dash, 0.115f, 0.050f, {Finish::SCREEN});
        m_body.addBox(Vec3{-0.268f, floor + 0.70f, helm.z + 0.24f}, {0.012f, 0.05f, 0.05f}, 0.008f, 1, {Finish::TRIM});
        const std::array lever{
            Vec3{-0.275f, floor + 0.71f, helm.z + 0.24f},
            Vec3{-0.300f, floor + 0.78f, helm.z + 0.225f},
            Vec3{-0.300f, floor + 0.86f, helm.z + 0.200f}};
        m_body.addTube(lever, 0.010f, 7, {Finish::BRIGHT});
        addSideLights(m_boat, m_body, {0.0f, floor + 0.915f, front - 0.16f});
    }

    void addTubeFittings() {
        const float lift = m_radius - 0.002f;
        std::vector<Vec3> line;
        constexpr std::size_t HANDS = 6;
        for (std::size_t hand = 0; hand <= HANDS; ++hand) {
            const float along = std::lerp(0.20f, 0.86f, static_cast<float>(hand) / HANDS);
            const Vec3 at = tubeAt(along) + (UP * 0.80f + LEFT * 0.60f) * lift;
            line.push_back(at);
            if (hand < HANDS) {
                const float next = std::lerp(0.20f, 0.86f, (static_cast<float>(hand) + 0.5f) / HANDS);
                line.push_back(tubeAt(next) + (UP * 0.62f + LEFT * 0.78f) * (lift + 0.012f));
            }
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            side.addTube(smoothLine(line, 3), 0.007f, 6, own(0x20242A));
            for (std::size_t hand = 0; hand < line.size(); hand += 2) {
                side.addBox(
                    line[hand],
                    {0.032f, 0.006f, 0.032f},
                    0.005f,
                    1,
                    {Finish::CARGO},
                    Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, -0.64f));
            }
            for (const float along : {0.34f, 0.62f}) {
                const Vec3 at = tubeAt(along) + UP * (lift + 0.002f);
                const std::array grip{
                    at + Vec3{0.0f, 0.0f, -0.080f},
                    at + Vec3{0.0f, 0.035f, -0.055f},
                    at + Vec3{0.0f, 0.035f, 0.055f},
                    at + Vec3{0.0f, 0.0f, 0.080f}};
                side.addTube(smoothLine(grip, 3), 0.008f, 7, {Finish::TRIM});
            }
        });
        const Vec3 nose = tubeAt(1.0f);
        addCoil(m_boat, m_body, {0.0f, m_plan.m_floor + 0.342f, m_hull.sheer(0.80f).z + 0.05f}, 0.10f);
        m_body.addBox(nose + UP * lift, {0.050f, 0.014f, 0.070f}, 0.010f, 1, {Finish::CARGO});
        addCleat(m_boat, m_body, nose + UP * (lift + 0.012f), 0.8f);
    }

    BoatDraft& m_boat;
    const BoatPlan& m_plan;
    const BoatHull& m_hull;
    MeshDraft& m_body;
    bool m_isNear = false;
    float m_radius = 0.21f;
};

}  // namespace

void addInflatableBoat(BoatDraft& boat) {
    InflatableBoat(boat).build();
}

}  // namespace MakersDozen::Vehicles
