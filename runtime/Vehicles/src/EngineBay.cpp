#include "EngineBay.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "EngineBlock.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec2.h"
#include "SheetMesh.h"
#include "SmallParts.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr float DEEP = 0.45f;
/// How far below the bonnet everything ends.
constexpr float HEADROOM = 0.040f;
/// How far below the bonnet its seat is, and how wide that is.
constexpr float SEAT_DEPTH = 0.026f;
constexpr float SEAT_WIDTH = 0.030f;
/// How deep the panel is that the lock of the bonnet is on, and how thick what is below it.
constexpr float LOCK_PANEL = 0.115f;
constexpr float RADIATOR_THICK = 0.036f;
constexpr float SHROUD = 0.050f;
constexpr float TOWER_RADIUS = 0.105f;
/// How far the towers stand out of the wings at most.
constexpr float TOWER_RISE = 0.175f;
/// How much room the booster of the brakes needs in front of the wall to the cabin.
constexpr float BOOSTER_ROOM = 0.210f;
/// How far the ribs under the bonnet are from its outside, how deep they are and half their width.
constexpr float RIB_ROOM = 0.011f;
constexpr float RIB_DEPTH = 0.013f;
constexpr float RIB_WIDE = 0.034f;
/// How far the engine is from the wall behind it and from the fan ahead of it.
constexpr float ENGINE_ROOM = 0.020f;

constexpr Dress PAINTED{Finish::PAINT};
constexpr Dress PLASTIC{Finish::TRIM};
constexpr Dress BLACK = metal(Metal::BLACK);
constexpr Dress STEEL{Finish::STEEL};
constexpr Dress ALUMINIUM = metal(Metal::ALUMINIUM);
constexpr Dress MILKY{Finish::OWN, 0, 0xD9D6C6};
constexpr Dress BLUE{Finish::OWN, 0, 0x1C5FB8};
constexpr Dress RED{Finish::OWN, 0, 0xB8201C};
constexpr Dress FELT{Finish::OWN, 0, 0x4A4B4E};
constexpr Dress LABEL{Finish::OWN, 0, 0xD8D4C4};

class BayBuilder final {
public:
    BayBuilder(
        const VehicleRecipe& recipe,
        const VehicleFrame& frame,
        const Hull& hull,
        const BodySeams& seams,
        const ShapeDetail& detail,
        MeshDraft& mesh,
        MeshDraft& bonnet) :
            m_recipe(recipe),
            m_frame(frame),
            m_hull(hull),
            m_seams(seams),
            m_detail(detail),
            m_mesh(mesh),
            m_bonnet(bonnet),
            m_corner(seams.m_bonnetCorner),
            m_tip(hull.edge(seams.m_bonnetEdge)),
            m_wing(frame.frontAxle().m_across - 0.5f * frame.frontAxle().m_tyreWidth - 0.182f),
            m_floor(frame.m_sill + 0.04f),
            m_rear(frame.m_cowl + 0.030f),
            m_front(hull.edge(0.0f).z - 0.012f - LOCK_PANEL),
            m_shelf(frame.frontAxle().m_wheelRadius + frame.m_archRadius + 0.025f),
            m_tower(frame.frontAxle().m_along - 0.020f) {
    }

    void build() {
        addWings();
        addFirewall();
        addTowers();
        addLockPanel();
        addNoseCover();
        addUnderside();
        addRadiator();
        placeEngine();
        addMount();
        addBattery();
        addAirBox();
        addBrakes();
        addTanks();
        addRadiatorHoses();
        addBrace();
        addWiring();
    }

private:
    /// How high something at `across` and `along` may be.
    [[nodiscard]] float under(float across, float along) const {
        return m_hull.coverHeight(std::min(std::abs(across), sideAt(along)), along) - HEADROOM;
    }

    /// How high a thing around `across` and `along`, `half` large, may be.
    [[nodiscard]] float under(float across, float along, const Vec2& half) const {
        float least = under(across, along);
        for (const float side : {-1.0f, 1.0f}) {
            for (const float end : {-1.0f, 1.0f}) {
                least = std::min(least, under(across + side * half.x, along + end * half.y));
            }
        }
        return least;
    }

    /// How far from the middle the edge of the bonnet is at `along`.
    [[nodiscard]] float sideAt(float along) const noexcept {
        const float share = std::clamp((along - m_corner.z) / (m_tip.z - m_corner.z), 0.0f, 1.0f);
        return std::lerp(m_corner.x, m_tip.x, share);
    }

    /// A line along the wing: how far from the middle and how high it is, and how much light reaches it.
    struct WingLine {
        float m_across = 0.0f;
        float m_up = 0.0f;
        float m_shade = 1.0f;
    };

    static constexpr std::size_t WING_LINES = 6;

    /// The lines that the wings are bent along, from the edge of the bonnet down.
    [[nodiscard]] WingLine wingLine(std::size_t line, float along) const {
        const float side = sideAt(along);
        const float top = m_hull.coverHeight(side, along) - SEAT_DEPTH;
        const float shelf = std::min(m_shelf, top - 0.09f);
        const std::array<WingLine, WING_LINES> lines{{
            {side + 0.014f, top + 0.004f, 0.8f},
            {side - SEAT_WIDTH, top, 1.0f},
            {side - SEAT_WIDTH - 0.006f, top - 0.030f, 0.9f},
            {std::max(m_wing, side - 0.115f), shelf + 0.012f, 0.75f},
            {m_wing, shelf - 0.012f, 0.65f},
            {m_wing, m_floor, 0.32f},
        }};
        return lines[line];
    }

    /// How far from the middle the wing is at `along` and at the height `up`.
    [[nodiscard]] float wingAt(float along, float up) const {
        for (std::size_t line = 1; line + 1 < WING_LINES; ++line) {
            const WingLine high = wingLine(line, along);
            const WingLine low = wingLine(line + 1, along);
            if (up >= low.m_up) {
                const float share = std::clamp((high.m_up - up) / (high.m_up - low.m_up), 0.0f, 1.0f);
                return std::lerp(high.m_across, low.m_across, share);
            }
        }
        return m_wing;
    }

    /// A shelf on the wing at the side `side` for what stands `half` wide around `across` and at `along`. Its top is at
    /// `up`.
    void addShelf(float side, float across, float along, float up, const Vec2& half) {
        constexpr float THICK = 0.007f;
        const float wall = std::max(wingAt(along - half.y, up), wingAt(along + half.y, up)) + 0.010f;
        const float inner = std::min(across - half.x, wall);
        const float outer = std::max(across, wall);
        m_mesh.addBox(
            {side * 0.5f * (outer + inner), up - THICK, along},
            {0.5f * (outer - inner), THICK, half.y},
            0.003f,
            1,
            BLACK,
            {},
            0.8f);
    }

    /// The panels between the engine and the wheels, from the edge of the bonnet down.
    void addWings() {
        const float rear = m_corner.z - 0.050f;
        const float front = m_tip.z - 0.010f;
        const auto columns = evenly(rear, front, std::max<std::size_t>(m_detail.pieces(16, 5), 4));
        addBothSides(m_mesh, [&](MeshDraft& side) {
            for (std::size_t row = 0; row + 1 < WING_LINES; ++row) {
                const auto surface = [&](float along, float down) {
                    const WingLine from = wingLine(row, along);
                    const WingLine to = wingLine(row + 1, along);
                    const Vec3 way{to.m_across - from.m_across, to.m_up - from.m_up, 0.0f};
                    return SheetPoint{
                        {std::lerp(from.m_across, to.m_across, down), std::lerp(from.m_up, to.m_up, down), along},
                        normalize(Vec3{way.y, -way.x, 0.0f}),
                        {},
                        std::lerp(from.m_shade, to.m_shade, down)};
                };
                side.add(Sheet{columns, std::array{0.0f, 1.0f}, surface}, PAINTED);
            }
            if (!m_detail.m_hasTrifles) {
                return;
            }
            for (const float share : {0.14f, 0.42f, 0.70f, 0.94f}) {
                const float along = std::lerp(rear + 0.05f, front - 0.03f, share);
                const float across = sideAt(along) - 0.5f * SEAT_WIDTH;
                const float up = m_hull.coverHeight(across, along) - SEAT_DEPTH + 0.002f;
                addBolt(side, m_detail, {across, up, along}, {0.0f, 1.0f, 0.0f}, 0.008f, PAINTED);
            }
        });
    }

    /// The wall to the cabin with its mat, and the box below the windscreen where the wipers are moved from.
    void addFirewall() {
        const std::size_t steps = m_detail.pieces(6, 2);
        const float wide = sideAt(m_rear + 0.05f) - SEAT_WIDTH;
        const auto columns = evenly(0.0f, wide, steps);
        const float ledge = m_corner.z - 0.012f;
        const auto topAt = [&](float across) { return m_hull.coverHeight(across, ledge) - 0.015f; };
        const auto lip = [&](float across, float down) {
            return SheetPoint{
                {across, topAt(across) - 0.075f * down, ledge}, {0.0f, 0.0f, 1.0f}, {}, std::lerp(0.95f, 0.8f, down)};
        };
        const auto under = [&](float across, float back) {
            return SheetPoint{
                {across, topAt(across) - 0.075f, std::lerp(ledge, m_rear, back)}, {0.0f, -1.0f, 0.0f}, {}, DEEP};
        };
        const auto mat = [&](float across, float down) {
            return SheetPoint{
                {across, std::lerp(topAt(across) - 0.075f, m_floor, down), m_rear},
                {0.0f, 0.0f, 1.0f},
                {},
                std::lerp(0.7f, 0.32f, down)};
        };
        const std::array ends{0.0f, 1.0f};
        addBothSides(m_mesh, [&](MeshDraft& side) {
            side.add(Sheet{columns, ends, lip}, PLASTIC);
            side.add(Sheet{columns, ends, under}, PLASTIC);
            side.add(Sheet{columns, ends, mat}, FELT);
            if (!m_detail.m_hasTrifles) {
                return;
            }
            for (const float across : {0.10f, 0.28f, 0.44f}) {
                const float up = topAt(across) - 0.125f;
                const std::array button{
                    LathePoint{0.013f, -0.001f, 0.6f},
                    LathePoint{0.011f, 0.004f, 0.9f},
                    LathePoint{0.0f, 0.005f, 0.9f}};
                side.addLathe({across, up, m_rear}, {0.0f, 0.0f, 1.0f}, button, 8, PLASTIC);
            }
        });
        const float foil = topAt(0.12f) - 0.255f;
        m_mesh.addBox({0.0f, foil, m_rear + 0.001f}, {0.24f, 0.105f, 0.004f}, 0.003f, 1, ALUMINIUM, {}, 0.75f);
    }

    /// How high the tops of the front suspension are.
    [[nodiscard]] float towerTop() const {
        return std::min(under(m_wing, m_tower, {0.08f, 0.08f}) - 0.045f, m_shelf + TOWER_RISE);
    }

    [[nodiscard]] float towerAcross() const noexcept {
        return m_wing + 0.045f;
    }

    /// The tops of the front suspension, which stand up from the wings beside the engine.
    void addTowers() {
        const float top = towerTop();
        const std::size_t segments = m_detail.pieces(32, 12);
        addBothSides(m_mesh, [&](MeshDraft& side) {
            const std::array dome{
                LathePoint{TOWER_RADIUS + 0.050f, m_floor - top, DEEP},
                LathePoint{TOWER_RADIUS + 0.044f, -0.340f, 0.5f},
                LathePoint{TOWER_RADIUS + 0.030f, -0.160f, 0.7f},
                LathePoint{TOWER_RADIUS + 0.008f, -0.040f, 0.9f},
                LathePoint{TOWER_RADIUS - 0.008f, -0.010f},
                LathePoint{TOWER_RADIUS - 0.030f, 0.0f},
                LathePoint{0.052f, 0.0f}};
            const Vec3 middle{towerAcross(), top, m_tower};
            side.addSmoothLathe(middle, {0.0f, 1.0f, 0.0f}, dome, segments, PAINTED);
            const std::array bearing{
                LathePoint{0.056f, -0.002f, 0.6f},
                LathePoint{0.054f, 0.007f, 0.9f},
                LathePoint{0.034f, 0.012f},
                LathePoint{0.030f, 0.026f},
                LathePoint{0.014f, 0.029f},
                LathePoint{0.0f, 0.029f}};
            side.addLathe(middle, {0.0f, 1.0f, 0.0f}, bearing, segments, PLASTIC);
            addRod(side, middle, middle + Vec3{0.0f, 0.040f, 0.0f}, {0.009f, 0.009f}, 6, STEEL);
            for (std::size_t index = 0; index < 3; ++index) {
                const float angle = TURN * (static_cast<float>(index) + 0.25f) / 3.0f;
                const Vec3 at = middle + Vec3{0.066f * std::cos(angle), 0.001f, 0.066f * std::sin(angle)};
                addBolt(side, m_detail, at, {0.0f, 1.0f, 0.0f}, 0.010f);
            }
        });
    }

    /// The black cover from the panel with the lock down to the top of the grille.
    void addNoseCover() {
        const auto columns = evenly(0.0f, m_seams.m_bonnetEdge, m_detail.pieces(10, 4));
        const auto surface = [&](float around, float down) {
            const Vec3 edge = m_hull.edge(around);
            const Vec3 from{edge.x, m_hull.coverHeight(edge.x, edge.z - 0.012f) - SEAT_DEPTH - 0.004f, edge.z - 0.016f};
            const SheetPoint lip = m_hull.wall(around, 1.0f, Hull::Side::WALL);
            const Vec3 to = lip.m_position - lip.m_normal * 0.022f - Vec3{0.0f, 0.010f, 0.0f};
            const Vec3 way = to - from;
            const Vec3 out =
                normalize(Vec3{lip.m_normal.x * -way.y, std::hypot(way.x, way.z), lip.m_normal.z * -way.y});
            return SheetPoint{lerp(from, to, down), out, {}, std::lerp(0.95f, 0.75f, down)};
        };
        addBothSides(
            m_mesh, [&](MeshDraft& side) { side.add(Sheet{columns, std::array{0.0f, 1.0f}, surface}, PLASTIC); });
    }

    /// A rib pressed into the underside of the bonnet, along `line` seen from above.
    void addRib(MeshDraft& mesh, std::initializer_list<Vec3> line, float wide) const {
        const std::vector<Vec3> path = smoothLine(line, m_detail.pieces(5, 2));
        const std::array profile{-1.0f, -0.55f, 0.55f, 1.0f};
        std::vector<float> rows;
        for (std::size_t index = 0; index < path.size(); ++index) {
            rows.push_back(static_cast<float>(index));
        }
        for (std::size_t strip = 0; strip + 1 < profile.size(); ++strip) {
            const auto surface = [&](float share, float row) {
                const auto index = static_cast<std::size_t>(std::lround(row));
                const Vec3 way = path[std::min(index + 1, path.size() - 1)] - path[index == 0 ? 0 : index - 1];
                const Vec3 across = normalize(Vec3{way.z, 0.0f, -way.x});
                const Vec3 at = path[index] + across * (share * wide);
                const float depth = std::abs(share) < 0.9f ? RIB_DEPTH : 0.0f;
                const float lean = strip == 1 ? 0.0f : strip == 0 ? -0.8f : 0.8f;
                return SheetPoint{
                    {at.x, m_hull.coverHeight(std::abs(at.x), at.z) - RIB_ROOM - depth, at.z},
                    normalize(across * lean - Vec3{0.0f, 1.0f, 0.0f}),
                    {},
                    depth > 0.0f ? 0.85f : 0.6f};
            };
            mesh.add(Sheet{std::array{profile[strip], profile[strip + 1]}, rows, surface}, PAINTED);
        }
    }

    /// The frame that stiffens the bonnet from below, with a mat against the noise between its ribs.
    void addUnderside() {
        const float inset = 0.050f;
        const float rear = m_corner.z + inset;
        const float front = m_hull.edge(0.0f).z - 0.075f;
        const auto side = [&](float along) { return sideAt(along) - inset; };
        const float corner = std::min(m_tip.z - 0.045f, front);
        const float knee = std::lerp(rear, front, 0.72f);
        addBothSides(m_bonnet, [&](MeshDraft& half) {
            addRib(half, {{0.0f, 0.0f, rear}, {0.5f * side(rear), 0.0f, rear}, {side(rear), 0.0f, rear}}, RIB_WIDE);
            addRib(
                half,
                {{side(rear), 0.0f, rear},
                 {side(0.5f * (rear + corner)), 0.0f, 0.5f * (rear + corner)},
                 {side(corner), 0.0f, corner}},
                RIB_WIDE);
            addRib(
                half,
                {{side(corner), 0.0f, corner},
                 {0.55f * side(corner), 0.0f, std::lerp(corner, front, 0.75f)},
                 {0.0f, 0.0f, front}},
                RIB_WIDE);
            addRib(
                half, {{0.055f, 0.0f, front - 0.02f}, {0.09f, 0.0f, knee}, {0.62f * side(rear), 0.0f, rear}}, 0.026f);
            addRib(
                half,
                {{side(corner), 0.0f, corner - 0.02f},
                 {0.45f * side(knee), 0.0f, std::lerp(rear, front, 0.45f)},
                 {0.03f, 0.0f, rear}},
                0.026f);
            if (m_detail.m_hasTrifles) {
                const float middle = std::lerp(rear, front, 0.5f);
                for (const Vec3& at :
                     {Vec3{0.80f * side(middle), 0.0f, middle}, Vec3{0.12f, 0.0f, std::lerp(rear, front, 0.22f)}}) {
                    const std::array button{
                        LathePoint{0.014f, 0.001f, 0.6f},
                        LathePoint{0.012f, -0.005f, 0.9f},
                        LathePoint{0.0f, -0.006f, 0.9f}};
                    const float up = m_hull.coverHeight(at.x, at.z) - RIB_ROOM + 0.002f;
                    half.addLathe(
                        {at.x, up, at.z}, {0.0f, 1.0f, 0.0f}, std::array{button[2], button[1], button[0]}, 8, PLASTIC);
                }
            }
        });
        const float catchAt = m_front + 0.055f;
        const float up = m_hull.coverHeight(0.0f, catchAt) - RIB_ROOM;
        m_bonnet.addBox({0.0f, up - 0.001f, catchAt}, {0.030f, 0.0025f, 0.026f}, 0.001f, 1, STEEL);
    }

    /// The panel across the front that the lock of the bonnet and the radiator are fixed to.
    void addLockPanel() {
        const float last = m_seams.m_bonnetEdge;
        const std::size_t steps = m_detail.pieces(10, 4);
        Outline outline;
        for (std::size_t index = 0; index <= 2 * steps; ++index) {
            const float share = static_cast<float>(index) / static_cast<float>(steps) - 1.0f;
            const Vec3 edge = m_hull.edge(std::abs(share) * last);
            outline.push_back({std::copysign(edge.x, share), edge.z - 0.012f, 0.0f});
        }
        const float side = sideAt(m_front) - SEAT_WIDTH;
        outline.push_back({side, std::min(m_front, m_tip.z - 0.050f), 0.012f});
        outline.push_back({0.62f * side, m_front, 0.02f});
        outline.push_back({-0.62f * side, m_front, 0.02f});
        outline.push_back({-side, std::min(m_front, m_tip.z - 0.050f), 0.012f});
        std::vector<Outline> holes;
        const float middle = m_front + 0.055f;
        if (m_detail.m_hasMarks) {
            for (const float across : {-0.36f, -0.21f, 0.21f, 0.36f}) {
                if (std::abs(across) + 0.06f < 0.62f * side) {
                    holes.push_back(
                        rectangleOf({across - 0.045f, middle - 0.013f}, {across + 0.045f, middle + 0.013f}, 0.012f));
                }
            }
        }
        const auto heightAt = [&](float across, float along) {
            return m_hull.coverHeight(std::abs(across), along) - SEAT_DEPTH;
        };
        CutoutMesh mesh = cutoutMesh(m_detail, PLASTIC, 0.028f, 0.004f);
        mesh.m_cell = m_detail.m_hasTrifles ? 0.08f : 0.16f;
        mesh.m_inside = PLASTIC;
        addCutout(m_mesh, outline, holes, mesh, [&](const Vec2& place) {
            return Vec3{place.x, heightAt(place.x, place.y), place.y};
        });
        const float lock = std::min(heightAt(0.0f, middle), under(0.0f, middle, {0.0f, 0.024f}) + HEADROOM - 0.022f);
        m_mesh.addBox({0.0f, lock - 0.006f, middle}, {0.036f, 0.010f, 0.030f}, 0.004f, 1, STEEL);
        m_mesh.addBox({0.0f, lock + 0.002f, middle}, {0.008f, 0.005f, 0.024f}, 0.002f, 1, PLASTIC);
        if (!m_detail.m_hasTrifles) {
            return;
        }
        for (const float across : {-0.09f, 0.09f}) {
            const Vec3 at{across, heightAt(across, middle), middle};
            addBolt(m_mesh, m_detail, at, {0.0f, 1.0f, 0.0f}, 0.009f);
        }
        const float rest = 0.52f * side;
        for (const float across : {-rest, rest}) {
            const float along = m_front + 0.075f;
            const Vec3 top{across, under(across, along, {0.013f, 0.013f}) + HEADROOM - 0.016f, along};
            addRod(m_mesh, top - Vec3{0.0f, 0.016f, 0.0f}, top, {0.013f, 0.010f}, 10, {Finish::RUBBER});
        }
    }

    [[nodiscard]] float radiatorHalf() const {
        return std::min(0.86f * sideAt(m_front) - 0.04f, 0.42f);
    }

    [[nodiscard]] float radiatorTop() const {
        return under(radiatorHalf(), m_front) - 0.022f;
    }

    /// The radiator behind the lock panel, between its tanks, and its fan in a frame.
    void addRadiator() {
        const float half = radiatorHalf();
        const float top = radiatorTop();
        const float middle = 0.5f * (m_floor + top);
        const float high = 0.5f * (top - m_floor);
        const float along = m_front + 0.040f;
        m_mesh.addBox(
            {0.0f, middle, along}, {half, high, 0.5f * RADIATOR_THICK}, 0.0f, 0, {Finish::GRILLE, 6}, {}, 0.7f);
        for (const float side : {-1.0f, 1.0f}) {
            m_mesh.addBox(
                {side * (half + 0.018f), middle, along},
                {0.022f, high + 0.004f, 0.5f * RADIATOR_THICK + 0.006f},
                0.008f,
                1,
                PLASTIC);
        }
        m_mesh.addBox(
            {0.0f, top + 0.006f, along}, {half, 0.010f, 0.5f * RADIATOR_THICK + 0.004f}, 0.004f, 1, ALUMINIUM);
        for (const float side : {-1.0f, 1.0f}) {
            m_mesh.addBox(
                {side * 0.6f * half, top + 0.012f, along}, {0.022f, 0.012f, 0.010f}, 0.004f, 1, {Finish::RUBBER});
        }
        const float back = along - 0.5f * RADIATOR_THICK;
        const bool isDriven = m_recipe.m_engine == Engine::DIESEL;
        const float radius = std::min(high - 0.02f, 0.200f);
        const float across = isAcross(m_recipe.m_engine) ? 0.10f : 0.0f;
        Outline frame = rectangleOf({-half, m_floor + 0.01f}, {half, top - 0.006f}, 0.04f);
        for (Corner& corner : frame) {
            corner.m_along = -corner.m_along;
        }
        const std::array holes{ringOf(-across, middle, radius, 12)};
        CutoutMesh mesh = cutoutMesh(m_detail, PLASTIC, 0.030f, 0.006f);
        mesh.m_cell = 1.0f;
        mesh.m_hasBack = false;
        mesh.m_shade = 0.75f;
        addCutout(m_mesh, frame, holes, mesh, [&](const Vec2& place) { return Vec3{place.x, place.y, back - 0.034f}; });
        if (isDriven) {
            return;
        }
        const Vec3 hub{across, middle, back - 0.022f};
        addRod(m_mesh, hub + Vec3{0, 0, 0.02f}, hub - Vec3{0, 0, 0.026f}, {0.052f, 0.046f}, 16, PLASTIC, 0.8f);
        const std::size_t blades = m_detail.m_hasTrifles ? 9 : 5;
        for (std::size_t index = 0; index < blades; ++index) {
            const Quat turn =
                Quat::fromAxisAngle({0, 0, 1}, TURN * static_cast<float>(index) / static_cast<float>(blades));
            m_mesh.addBox(
                hub + rotate(turn, Vec3{0.0f, 0.5f * (radius + 0.040f), 0.004f}),
                {0.026f, 0.5f * (radius - 0.050f), 0.0025f},
                0.0f,
                0,
                PLASTIC,
                turn * Quat::fromAxisAngle({0, 1, 0}, 0.5f),
                0.6f);
        }
        for (std::size_t index = 0; index < 3; ++index) {
            const Quat turn = Quat::fromAxisAngle({0, 0, 1}, TURN * (static_cast<float>(index) + 0.3f) / 3.0f);
            m_mesh.addBox(
                hub + rotate(turn, Vec3{0.0f, 0.5f * radius, -0.018f}),
                {0.010f, 0.5f * radius + 0.012f, 0.004f},
                0.002f,
                1,
                PLASTIC,
                turn);
        }
    }

    /// Puts the engine into the middle of the bay, as large as it is or as large as fits.
    void placeEngine() {
        const Engine engine = m_recipe.m_engine;
        const EngineSize size = sizeOf(engine);
        const bool isTurned = isAcross(engine);
        const float fan = engine == Engine::DIESEL ? 0.012f : SHROUD;
        const float front = m_front + 0.022f - fan - ENGINE_ROOM;
        const float room = front - (m_rear + ENGINE_ROOM);
        const float wide = 2.0f * (m_wing - 0.020f);
        const float along = size.m_ahead + size.m_behind;
        const float across = size.m_left + size.m_right;
        if (isTurned) {
            m_turn = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, -0.25f * TURN);
        }
        const auto place = [&](float scale) {
            m_scale = scale;
            const float spare = room - (isTurned ? across : along) * scale;
            const float beside = isTurned ? -m_wing + 0.020f + size.m_ahead * scale : 0.0f;
            const float ahead = isTurned ? size.m_left : size.m_ahead;
            m_origin = {beside, 0.0f, front - (isTurned ? 0.6f : 0.4f) * spare - ahead * scale};
            const Vec3 least = onBay({-size.m_right, 0.0f, -size.m_behind});
            const Vec3 most = onBay({size.m_left, 0.0f, size.m_ahead});
            const Vec3 middle = (least + most) * 0.5f;
            const Vec2 top = isTurned ? Vec2{0.30f * std::abs(most.x - least.x), 0.40f * std::abs(most.z - least.z)}
                                      : Vec2{0.40f * std::abs(most.x - least.x), 0.45f * std::abs(most.z - least.z)};
            return under(middle.x, middle.z, top);
        };
        const float fits = isTurned ? std::min(wide / along, room / across) : room / along;
        const float highest = place(std::min(fits, 1.0f));
        const float ground = m_frame.m_sill + 0.010f;
        const float top = place(std::min(m_scale, (highest - ground) / (size.m_up + size.m_down)));
        m_origin.y = top - size.m_up * m_scale;
        m_engine = engineOf(engine, m_detail);
        ShapeMesh mesh = m_engine.m_mesh.mesh();
        for (ShapeVertex& vertex : mesh.m_vertices) {
            vertex.m_position = onBay(vertex.m_position);
            vertex.m_normal = rotate(m_turn, vertex.m_normal);
        }
        m_mesh.addMesh(mesh);
    }

    /// Where a place on the engine is in the bay.
    [[nodiscard]] Vec3 onBay(const Vec3& place) const {
        return m_origin + rotate(m_turn, place * m_scale);
    }

    /// What the engine hangs on.
    void addMount() {
        const Vec3 at = onBay(m_engine.m_mount);
        if (!isAcross(m_recipe.m_engine)) {
            return;
        }
        const Vec3 wall{-m_wing - 0.004f, std::min(at.y, m_shelf - 0.05f), at.z};
        const Vec3 rubber{-m_wing + 0.050f, wall.y, wall.z};
        m_mesh.addBox(
            {0.5f * (wall.x + rubber.x), wall.y - 0.030f, wall.z}, {0.055f, 0.010f, 0.045f}, 0.004f, 1, BLACK);
        addRod(
            m_mesh, rubber - Vec3{0, 0.028f, 0}, rubber + Vec3{0, 0.022f, 0}, {0.036f, 0.030f}, 14, {Finish::RUBBER});
        const Vec3 head = rubber + Vec3{0, 0.026f, 0};
        const Vec3 way = at - head;
        m_mesh.addBox(
            lerp(head, at, 0.45f),
            {0.55f * std::hypot(way.x, way.y) + 0.028f, 0.009f, 0.030f},
            0.005f,
            1,
            metal(Metal::CAST),
            Quat::fromAxisAngle({0, 0, 1}, std::atan2(way.y, way.x)));
        addBolt(m_mesh, m_detail, rubber + Vec3{0, 0.030f, 0}, {0, 1, 0}, 0.011f);
    }

    /// The middle of the room between the tower and the lock panel, beside the engine.
    [[nodiscard]] Vec3 corner(float side, const Vec2& half) const {
        const float least = m_tower + TOWER_RADIUS + 0.020f + half.y;
        const float most = m_front - 0.012f - half.y;
        const float along = std::max(0.5f * (least + most), most - 0.10f);
        const float across = std::min(sideAt(along + half.y), sideAt(along - half.y)) - SEAT_WIDTH - 0.014f - half.x;
        return {side * across, 0.0f, along};
    }

    /// The battery at the left front, with a red cover over one of its terminals, in its tray.
    void addBattery() {
        const Vec2 half{0.086f, 0.118f};
        Vec3 at = corner(1.0f, half);
        const float top = under(at.x, at.z, half) - 0.030f;
        const float high = 0.092f;
        at.y = top - high;
        const std::size_t steps = m_detail.pieces(2, 1);
        m_mesh.addBox(at - Vec3{0, 0.012f, 0}, {half.x, high - 0.010f, half.y}, 0.006f, steps, PLASTIC);
        m_mesh.addBox({at.x, top - 0.012f, at.z}, {half.x + 0.003f, 0.012f, half.y + 0.003f}, 0.005f, steps, BLACK);
        addShelf(1.0f, at.x, at.z, at.y - high + 0.004f, {half.x + 0.012f, half.y + 0.012f});
        const std::array ends{-0.080f, 0.080f};
        for (std::size_t index = 0; index < ends.size(); ++index) {
            const Vec3 pole{at.x - 0.046f, top, at.z + ends[index]};
            const std::array post{LathePoint{0.010f, -0.002f}, LathePoint{0.0085f, 0.016f}, LathePoint{0.0f, 0.016f}};
            m_mesh.addLathe(pole, {0, 1, 0}, post, m_detail.pieces(12, 6), STEEL);
            if (index == 0) {
                m_mesh.addBox(pole + Vec3{0.004f, 0.012f, 0}, {0.024f, 0.013f, 0.019f}, 0.006f, steps, RED);
            } else {
                m_mesh.addBox(pole + Vec3{0, 0.007f, 0}, {0.019f, 0.006f, 0.015f}, 0.003f, 1, STEEL);
            }
        }
        const float bar = at.z;
        m_mesh.addBox({at.x, top + 0.004f, bar}, {half.x + 0.014f, 0.004f, 0.011f}, 0.002f, 1, BLACK);
        if (!m_detail.m_hasTrifles) {
            return;
        }
        m_mesh.addBox({at.x + 0.028f, top + 0.0005f, at.z - 0.060f}, {0.034f, 0.0008f, 0.030f}, 0.0f, 0, LABEL);
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 rod{at.x + side * (half.x + 0.009f), top + 0.012f, bar};
            addRod(m_mesh, rod, rod - Vec3{0, 2.0f * high + 0.014f, 0}, {0.004f, 0.004f}, 6, STEEL);
        }
        const Vec3 red{at.x - 0.046f, top + 0.014f, at.z - 0.080f};
        const Vec3 black{at.x - 0.046f, top + 0.008f, at.z + 0.080f};
        addCable(
            m_mesh,
            m_detail,
            {red,
             red + Vec3{-0.050f, 0.004f, -0.020f},
             red + Vec3{-0.075f, -0.085f, -0.050f},
             {m_wing - 0.02f, m_shelf - 0.12f, red.z - 0.06f}},
            0.0075f,
            RED);
        addCable(
            m_mesh,
            m_detail,
            {black,
             black + Vec3{-0.050f, 0.002f, 0.004f},
             black + Vec3{-0.072f, -0.10f, -0.004f},
             {m_wing - 0.004f, m_shelf - 0.16f, black.z - 0.02f}},
            0.0075f);
    }

    /// The box with the air filter, and the pipe from there to the engine.
    void addAirBox() {
        const std::size_t steps = m_detail.pieces(2, 1);
        const Vec3 intake = onBay(m_engine.m_intake);
        const Vec3 way = rotate(m_turn, m_engine.m_intakeWay);
        if (m_recipe.m_engine == Engine::STRAIGHT_SIX) {
            addWideAirBox();
            return;
        }
        const bool isBeside = isAcross(m_recipe.m_engine);
        Vec2 half = isBeside ? Vec2{0.088f, 0.100f} : Vec2{0.080f, 0.125f};
        Vec3 at = corner(-1.0f, half);
        if (isBeside) {
            const float gearbox = onBay({0.0f, 0.0f, -0.42f}).x;
            at = {std::min(gearbox, m_wing - half.x - 0.055f), 0.0f, m_origin.z - 0.015f};
        }
        const float top = under(at.x, at.z, half) - 0.018f;
        at.y = top - 0.085f;
        const auto plan = [&](float grown, float round) {
            return rectangleOf(
                {at.x - half.x - grown, at.z - half.y - grown}, {at.x + half.x + grown, at.z + half.y + grown}, round);
        };
        addSlab(m_mesh, m_detail, plan(-0.008f, 0.025f), top, 0.050f, PLASTIC, 0.014f);
        addSlab(m_mesh, m_detail, plan(0.004f, 0.022f), top - 0.048f, 0.014f, PLASTIC, 0.002f);
        addSlab(m_mesh, m_detail, plan(-0.004f, 0.022f), top - 0.060f, 0.110f, PLASTIC, 0.002f);
        if (m_detail.m_hasTrifles) {
            for (std::size_t index = 0; index < 5; ++index) {
                const float along = at.z + (static_cast<float>(index) - 2.0f) * 0.34f * half.y;
                m_mesh.addBox({at.x, top + 0.001f, along}, {0.62f * half.x, 0.003f, 0.004f}, 0.002f, 1, PLASTIC);
            }
            for (const float side : {-1.0f, 1.0f}) {
                for (const float end : {-0.55f, 0.55f}) {
                    m_mesh.addBox(
                        {at.x + side * (half.x + 0.005f), top - 0.052f, at.z + end * half.y},
                        {0.003f, 0.018f, 0.009f},
                        0.001f,
                        1,
                        STEEL);
                }
            }
            m_mesh.addBox({at.x + 0.1f * half.x, top + 0.0045f, at.z}, {0.030f, 0.0006f, 0.022f}, 0.0f, 0, LABEL);
        }
        addShelf(at.x < 0.0f ? -1.0f : 1.0f, std::abs(at.x), at.z, top - 0.166f, {half.x + 0.006f, 0.030f});
        const float inside = at.x > 0.0f ? -1.0f : 1.0f;
        const Vec3 mouth = isBeside ? Vec3{at.x, top - 0.032f, at.z - half.y + 0.006f}
                                    : Vec3{at.x + inside * (half.x - 0.006f), top - 0.036f, at.z - 0.030f};
        const Vec3 out = isBeside ? Vec3{0.0f, 0.0f, -1.0f} : Vec3{inside, 0.0f, 0.0f};
        const float radius = 0.036f * std::max(m_scale, 0.85f);
        if (isBeside) {
            const Vec3 bend = mouth + out * 0.070f;
            const Vec3 low{
                std::max(0.35f * intake.x + 0.65f * at.x, intake.x + 0.05f),
                0.5f * (bend.y + intake.y),
                0.5f * (bend.z + intake.z)};
            addHose(m_mesh, m_detail, {mouth, bend, low, intake + way * 0.05f, intake}, radius, HoseKind::RIBBED);
        } else {
            const float hop =
                std::min(under(0.5f * mouth.x, mouth.z) - radius - 0.006f, std::max(mouth.y, intake.y) + 0.03f);
            const Vec3 ahead = intake + way * 0.055f;
            addHose(
                m_mesh,
                m_detail,
                {mouth,
                 mouth + out * 0.055f,
                 {0.45f * mouth.x + 0.55f * intake.x, hop, 0.5f * (mouth.z + ahead.z)},
                 ahead,
                 intake},
                radius,
                HoseKind::SMOOTH,
                m_recipe.m_engine == Engine::V_EIGHT ? PLASTIC : ALUMINIUM);
        }
        const Vec3 snorkel{at.x, top - 0.036f, at.z + half.y - 0.01f};
        const Vec3 nose{at.x, radiatorTop() - 0.01f, m_front + 0.010f};
        m_mesh.addBox(
            (snorkel + nose) * 0.5f,
            {0.045f, 0.022f, 0.5f * length(nose - snorkel)},
            0.008f,
            steps,
            PLASTIC,
            Quat::fromAxisAngle({1, 0, 0}, std::atan2(snorkel.y - nose.y, nose.z - snorkel.z)));
    }

    /// A flat air box across the front of the bay, ahead of the engine.
    void addWideAirBox() {
        const float half = std::min(radiatorHalf(), 0.36f);
        const float front = m_front + 0.030f;
        const float rear = onBay({0.0f, 0.0f, 0.330f}).z;
        const float top = std::min(under(half, front), under(half, rear)) - 0.004f;
        const Outline outline{
            {-half, rear + 0.055f, 0.03f},
            {-0.55f * half, rear, 0.03f},
            {0.75f * half, rear, 0.03f},
            {half, rear + 0.030f, 0.03f},
            {half, front - 0.035f, 0.03f},
            {0.16f, front, 0.02f},
            {-0.16f, front, 0.02f},
            {-half, front - 0.035f, 0.03f}};
        addSlab(m_mesh, m_detail, outline, top, 0.060f, PLASTIC, 0.012f);
        const float shoulder = 0.5f * (front + rear);
        for (std::size_t index = 0; index < 4 && m_detail.m_hasTrifles; ++index) {
            const float along = shoulder + (static_cast<float>(index) - 1.5f) * 0.022f;
            m_mesh.addBox({0.0f, top + 0.001f, along}, {0.80f * half, 0.003f, 0.003f}, 0.0015f, 1, PLASTIC);
        }
        for (const float side : {-1.0f, 1.0f}) {
            m_mesh.addBox({side * 0.50f * half, top - 0.036f, rear}, {0.011f, 0.024f, 0.005f}, 0.002f, 1, STEEL);
        }
        const Vec3 intake = onBay(m_engine.m_intake);
        const Vec3 way = rotate(m_turn, m_engine.m_intakeWay);
        const Vec3 mouth{-0.72f * half, top - 0.034f, rear + 0.050f};
        const float outside = std::min(-0.30f, onBay({-0.325f, 0.0f, 0.0f}).x);
        addHose(
            m_mesh,
            m_detail,
            {mouth,
             {outside, top - 0.050f, rear - 0.030f},
             {outside, 0.5f * (top + intake.y), 0.5f * (rear + intake.z)},
             intake + way * 0.045f + Vec3{0.0f, 0.02f, 0.0f},
             intake},
            0.034f,
            HoseKind::RIBBED);
    }

    /// The booster of the brakes on the wall behind the engine, before the driver, with the cylinder and its tank.
    void addBrakes() {
        const float side = m_recipe.m_steersFromRight ? -1.0f : 1.0f;
        const float across = std::min(0.40f, sideAt(m_rear + 0.1f) - SEAT_WIDTH - 0.135f);
        const float radius = 0.108f;
        const float up = m_hull.coverHeight(across, m_corner.z) - 0.095f - radius;
        const Vec3 at{side * across, up, m_rear};
        const std::array drum{
            LathePoint{0.060f, 0.0f, 0.5f},
            LathePoint{radius - 0.012f, 0.010f, 0.6f},
            LathePoint{radius - 0.004f, 0.036f, 0.8f},
            LathePoint{radius, 0.040f},
            LathePoint{radius, 0.050f},
            LathePoint{radius - 0.006f, 0.054f},
            LathePoint{radius - 0.022f, 0.076f},
            LathePoint{0.040f, 0.086f},
            LathePoint{0.0f, 0.087f}};
        m_mesh.addSmoothLathe(at, {0, 0, 1}, drum, m_detail.pieces(28, 10), BLACK);
        const Vec3 cylinder = at + Vec3{0, 0, 0.084f};
        const float reach = std::clamp(m_tower - TOWER_RADIUS - cylinder.z + 0.10f, 0.060f, 0.120f);
        addRod(
            m_mesh,
            cylinder,
            cylinder + Vec3{0, 0, reach},
            {0.022f, 0.020f},
            m_detail.pieces(14, 6),
            metal(Metal::CAST));
        const Vec3 tank = cylinder + Vec3{0, 0.050f, 0.5f * reach};
        m_mesh.addBox(tank, {0.034f, 0.030f, 0.046f}, 0.012f, m_detail.pieces(3, 1), MILKY);
        addRod(m_mesh, tank, tank + Vec3{0, 0.050f, 0.0f}, {0.022f, 0.022f}, m_detail.pieces(14, 6), PLASTIC);
        if (!m_detail.m_hasTrifles) {
            return;
        }
        for (const float offset : {0.030f, 0.070f}) {
            const Vec3 from = cylinder + Vec3{-side * 0.018f, 0.0f, std::min(offset, 0.8f * reach)};
            addCable(
                m_mesh,
                m_detail,
                {from,
                 from + Vec3{-side * 0.045f, 0.006f, 0.0f},
                 from + Vec3{-side * 0.060f, -0.060f, -0.02f},
                 {from.x - side * 0.055f, from.y - 0.150f, m_rear + 0.004f}},
                0.0030f,
                STEEL);
        }
    }

    /// The least place along the vehicle for something between the wall to the cabin and a tower, `half` as long, on
    /// the side `side`.
    [[nodiscard]] float behindTower(float side, float half) const noexcept {
        const bool hasBooster = m_recipe.m_steersFromRight == (side < 0.0f);
        return m_rear + half + (hasBooster ? BOOSTER_ROOM : 0.015f);
    }

    /// The tank of the coolant, and the neck where water for the windscreen is filled in.
    void addTanks() {
        const bool isBeside = isAcross(m_recipe.m_engine);
        const float side = isBeside ? -1.0f : 1.0f;
        const float along = isBeside ? corner(-1.0f, {0.05f, 0.06f}).z - 0.02f : m_tower - TOWER_RADIUS - 0.090f;
        const float across = sideAt(along) - SEAT_WIDTH - 0.085f;
        const float top = under(across, along, {0.06f, 0.06f}) - 0.045f;
        const Vec3 at{side * across, top - 0.055f, along};
        const std::size_t steps = m_detail.pieces(4, 1);
        if (isBeside || along >= behindTower(side, 0.062f)) {
            m_mesh.addBox(at, {0.058f, 0.058f, 0.062f}, 0.030f, steps, MILKY);
            addShelf(side, across, along, at.y - 0.050f, {0.050f, 0.030f});
            const std::array cap{
                LathePoint{0.018f, -0.006f, 0.8f},
                LathePoint{0.018f, 0.008f, 0.9f},
                LathePoint{0.025f, 0.010f},
                LathePoint{0.025f, 0.030f},
                LathePoint{0.0f, 0.031f}};
            m_mesh.addLathe({at.x, top + 0.002f, along}, {0, 1, 0}, cap, m_detail.pieces(16, 7), PLASTIC);
        }
        const float neck = m_front - 0.030f;
        const float beside = sideAt(neck) - SEAT_WIDTH - 0.045f;
        const Vec3 mouth{-beside, under(beside, neck) - 0.030f, neck};
        addRod(
            m_mesh, mouth, {-m_wing, m_shelf - 0.20f, neck - 0.03f}, {0.021f, 0.026f}, m_detail.pieces(14, 6), MILKY);
        const std::array lid{
            LathePoint{0.030f, -0.006f, 0.8f},
            LathePoint{0.030f, 0.008f},
            LathePoint{0.026f, 0.012f},
            LathePoint{0.0f, 0.013f}};
        m_mesh.addLathe(mouth, {0, 1, 0}, lid, m_detail.pieces(16, 7), BLUE);
        m_mesh.addBox(mouth + Vec3{0.034f, 0.004f, 0.0f}, {0.012f, 0.004f, 0.009f}, 0.002f, 1, BLUE);
    }

    /// The thick hoses between the engine and the radiator.
    void addRadiatorHoses() {
        const float half = radiatorHalf();
        const float top = radiatorTop();
        const float back = m_front + 0.026f;
        const Vec3 out = onBay(m_engine.m_coolantOut);
        const Vec3 in = onBay(m_engine.m_coolantIn);
        const float hotSide = out.x < 0.0f ? -1.0f : 1.0f;
        const Vec3 hot{hotSide * (half + 0.016f), top - 0.055f, back};
        const Vec3 cold{(in.x < 0.0f ? -1.0f : 1.0f) * (half + 0.016f), m_floor + 0.08f, back};
        const float radius = 0.021f;
        const bool isBeside = isAcross(m_recipe.m_engine);
        const Vec3 outWay = isBeside ? Vec3{0.05f, 0.0f, 0.02f} : Vec3{0.0f, 0.0f, 0.045f};
        addHose(
            m_mesh,
            m_detail,
            {out,
             out + outWay,
             lerp(out + outWay, hot, 0.5f) + Vec3{0.0f, 0.020f, 0.0f},
             hot - Vec3{0, 0, 0.055f},
             hot},
            radius);
        addHose(
            m_mesh,
            m_detail,
            {in, in + outWay, lerp(in + outWay, cold, 0.5f), cold - Vec3{0, 0, 0.050f}, cold},
            radius);
        for (const Vec3& end : {hot, cold}) {
            addRod(m_mesh, end - Vec3{0, 0, 0.004f}, end + Vec3{0, 0, 0.014f}, {0.019f, 0.024f}, 10, PLASTIC);
        }
    }

    /// The bars from the towers to the wall behind an engine that is along the car.
    void addBrace() {
        const Engine engine = m_recipe.m_engine;
        if (engine != Engine::STRAIGHT_SIX && engine != Engine::V_EIGHT) {
            return;
        }
        const Dress dress = engine == Engine::V_EIGHT ? ALUMINIUM : BLACK;
        const float across = towerAcross();
        const float foot = towerTop();
        const float wall = m_corner.z - 0.016f;
        const float up = m_hull.coverHeight(0.0f, m_corner.z) - 0.052f;
        addBothSides(m_mesh, [&](MeshDraft& side) {
            const Vec3 from{across - 0.030f, foot + 0.022f, m_tower - 0.030f};
            const Vec3 to{0.10f, up, wall};
            addRod(side, from, to, {0.0125f, 0.0125f}, m_detail.pieces(12, 6), dress);
            side.addBox(to, {0.032f, 0.024f, 0.006f}, 0.003f, 1, dress);
            const std::array plate{
                LathePoint{0.086f, 0.0f, 0.8f},
                LathePoint{0.086f, 0.005f},
                LathePoint{0.050f, 0.005f},
                LathePoint{0.050f, 0.0f, 0.8f}};
            side.addLathe({across, foot + 0.006f, m_tower}, {0, 1, 0}, plate, m_detail.pieces(20, 8), dress);
            side.addBox(
                {across - 0.034f, foot + 0.016f, m_tower - 0.034f},
                {0.020f, 0.012f, 0.016f},
                0.004f,
                1,
                dress,
                Quat::fromAxisAngle({0, 1, 0}, 0.7f));
        });
    }

    /// The box of the fuses, and the thick bundles of wires along the walls.
    void addWiring() {
        const float side = isAcross(m_recipe.m_engine) ? 1.0f : -1.0f;
        const Vec2 half{0.062f, 0.085f};
        const float along = m_tower - TOWER_RADIUS - 0.022f - half.y;
        if (along >= behindTower(side, half.y)) {
            const float across = sideAt(along) - SEAT_WIDTH - 0.020f - half.x;
            const float top = under(across, along, half) - 0.012f;
            const Vec3 at{side * across, top, along};
            m_mesh.addBox(at - Vec3{0, 0.020f, 0}, {half.x, 0.020f, half.y}, 0.008f, m_detail.pieces(2, 1), PLASTIC);
            m_mesh.addBox(
                at - Vec3{0, 0.070f, 0}, {half.x - 0.006f, 0.035f, half.y - 0.006f}, 0.004f, 1, PLASTIC, {}, 0.7f);
            addShelf(side, across, along, top - 0.100f, {half.x, 0.030f});
        }
        if (!m_detail.m_hasTrifles) {
            return;
        }
        const float back = m_rear + 0.014f;
        const float high = m_hull.coverHeight(0.0f, m_corner.z) - 0.115f;
        const float wide = sideAt(m_rear + 0.06f) - SEAT_WIDTH - 0.03f;
        addCable(
            m_mesh,
            m_detail,
            {{-wide, high - 0.05f, back},
             {-0.5f * wide, high, back},
             {0.0f, high - 0.012f, back},
             {0.5f * wide, high, back},
             {wide, high - 0.05f, back}},
            0.011f);
        for (const float end : {-1.0f, 1.0f}) {
            const auto beside = [&](float place) {
                const float across = sideAt(place) - SEAT_WIDTH - 0.014f;
                return Vec3{end * across, m_hull.coverHeight(across, place) - SEAT_DEPTH - 0.040f, place};
            };
            addCable(
                m_mesh,
                m_detail,
                {{end * wide, high - 0.05f, back},
                 beside(m_rear + 0.10f),
                 beside(m_tower),
                 beside(0.5f * (m_tower + m_front)),
                 beside(m_front)},
                0.009f);
        }
    }

    const VehicleRecipe& m_recipe;
    const VehicleFrame& m_frame;
    const Hull& m_hull;
    const BodySeams& m_seams;
    const ShapeDetail& m_detail;
    MeshDraft& m_mesh;
    MeshDraft& m_bonnet;

    /// The ends of the left edge of the bonnet.
    Vec3 m_corner{};
    Vec3 m_tip{};
    /// How far from the middle the walls beside the engine are, low down.
    float m_wing = 0.45f;
    float m_floor = 0.2f;
    /// Where the wall to the cabin and the panel with the lock are.
    float m_rear = 0.9f;
    float m_front = 1.9f;
    /// How high the wings are above the wheels.
    float m_shelf = 0.7f;
    /// Where the front suspension is, along the vehicle.
    float m_tower = 1.3f;

    EngineMake m_engine{};
    /// Where the origin of the engine is, how it is turned and how large it is against its true size.
    Vec3 m_origin{};
    Quat m_turn{};
    float m_scale = 1.0f;
};

}  // namespace

void addEngineBay(
    const VehicleRecipe& recipe,
    const VehicleFrame& frame,
    const Hull& hull,
    const Cabin& cabin,
    const ShapeDetail& detail,
    ShapeDraft& draft) {
    if (detail.m_hasInterior) {
        BayBuilder(
            recipe,
            frame,
            hull,
            BodySeams::of(frame, hull, cabin),
            detail,
            draft[Part::ENGINE].m_solid,
            draft[Part::BONNET].m_solid)
            .build();
    }
}

}  // namespace MakersDozen::Vehicles
