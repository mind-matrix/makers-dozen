#include "Interior.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "BodyShell.h"
#include "CabinFittings.h"
#include "Dashboard.h"
#include "InteriorPlan.h"
#include "Junk/Core/Quat.h"
#include "Loft.h"
#include "Seat.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
/// The least between a floor and the metal at its corners.
constexpr float FLOOR_ROOM = 0.035f;
/// The wall between the engine and the cabin: how far below the bonnet it ends, and how many points its top has.
constexpr float BULKHEAD_BELOW = 0.006f;
constexpr std::size_t BULKHEAD_POINTS = 13;
constexpr float BULKHEAD_THICK = 0.010f;
/// How far the sides of the footwell reach behind the front edge of the door.
constexpr float FOOTWELL_OVERLAP = 0.03f;
/// How far the posts between the doors are inside the walls.
constexpr float POST_BEHIND = 0.014f;
/// How far what covers the sills ends inside the body.
constexpr float SILL_ROOM = 0.030f;
constexpr float FLOOR_SHADE = 0.45f;
constexpr float SHORTEST_BOOT = 0.05f;
constexpr float WALL_SHADE = 0.5f;
constexpr float BAY_SHADE = 0.55f;
/// How far the boards of a cargo room are inside its walls.
constexpr float BOARD = 0.045f;
/// How far a cover over the luggage is below the waist.
constexpr float COVER_BELOW = 0.035f;

class InteriorBuilder final {
public:
    InteriorBuilder(
        const VehicleRecipe& recipe,
        const VehicleFrame& frame,
        const Hull& hull,
        const Cabin& cabin,
        const ShapeDetail& detail,
        ShapeDraft& draft) :
            m_frame(frame),
            m_hull(hull),
            m_cabin(cabin),
            m_detail(detail),
            m_plan(interiorOf(recipe, frame)),
            m_draft(draft),
            m_body(draft[Part::BODY].m_solid) {
    }

    void build() {
        addFloor();
        addBulkhead();
        addPosts();
        addDashboard(m_plan, m_hull, m_cabin, m_detail, m_draft);
        addSeats();
        addCabinFittings(m_plan, m_frame, m_cabin, m_detail, m_body);
        switch (m_frame.m_rear) {
            case RearKind::BOOT:
                addRearWall();
                addSides(floorEnd(), m_plan.m_end, m_plan.m_floor);
                addBoot();
                break;
            case RearKind::TAILGATE:
                addLuggageRoom();
                break;
            case RearKind::BARN_DOORS:
                addPartition();
                addBoards(m_frame.m_doorSeams[1], m_plan.m_end, m_plan.m_floor, dressOf(CabinPattern::PLASTIC));
                addCargoRoom();
                break;
            case RearKind::BED:
            case RearKind::BOX:
                addRearWall();
                addBoards(floorEnd(), m_plan.m_end, m_plan.m_floor, dressOf(CabinPattern::PLASTIC));
                break;
        }
    }

private:
    /// A plate with the corners `a`, `b` and `c`, and the one opposite `a`.
    void addPlate(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& facing, Dress dress, float shade) {
        m_body.addStrip(std::array{a, b}, std::array{c, b + (c - a)}, facing, dress, shade);
    }

    /// The floor under the seats, up to the wall behind them, the seam behind the doors or the wheels.
    void addFloor() {
        const Dress carpet = dressOf(m_plan.m_kind == CabinKind::CAB ? CabinPattern::PLASTIC : CabinPattern::CARPET);
        const float half = m_plan.m_half;
        const float floor = m_plan.m_floor;
        const float rear = floorEnd();
        addPlate(
            {-half, floor, m_plan.m_bulkhead},
            {half, floor, m_plan.m_bulkhead},
            {-half, floor, rear},
            UP,
            carpet,
            FLOOR_SHADE);
        if (rear > m_plan.m_end + 0.01f && m_frame.m_rear != RearKind::TAILGATE) {
            const bool isBesideWheels = m_frame.m_rear == RearKind::BOOT;
            const auto across = [&](float along) {
                const float wide = isBesideWheels ? besideAt(along, floor) : half;
                return std::array{Vec3{-wide, floor, along}, Vec3{wide, floor, along}};
            };
            m_body.addStrip(across(rear), across(m_plan.m_end), UP, carpet, FLOOR_SHADE);
        }
        addSills();
        if (m_detail.m_hasTrifles && m_plan.m_kind != CabinKind::CAB) {
            for (const Vec3& hips : {m_plan.m_driver, m_plan.m_passenger}) {
                const Vec3 mat{hips.x, floor + 0.005f, hips.z + 0.55f};
                m_body.addBox(mat, {0.20f, 0.005f, 0.26f}, 0.004f, 1, {Finish::TRIM}, {}, FLOOR_SHADE);
            }
        }
    }

    /// What leads from the floor up to the lower edge of the doors.
    void addSills() {
        const float foot = BodySeams::of(m_frame, m_hull, m_cabin).m_doorFoot;
        for (const float side : {-1.0f, 1.0f}) {
            std::vector<Vec3> inner;
            std::vector<Vec3> outer;
            for (const float along : evenly(m_frame.m_doorSeams[0] + 0.02f, m_frame.m_doorSeams[2] - 0.02f, 5)) {
                const Vec3 edge = m_hull.wall(m_hull.aroundAt(along), foot).m_position;
                inner.push_back({side * m_plan.m_half, m_plan.m_floor, along});
                outer.push_back({side * (edge.x - SILL_ROOM), edge.y - 0.016f, along});
            }
            m_body.addStrip(inner, outer, UP, dressOf(CabinPattern::PLASTIC), FLOOR_SHADE);
        }
    }

    /// Where the floor of the cabin ends.
    [[nodiscard]] float floorEnd() const {
        const float seam = m_frame.m_doorSeams[2] + 0.01f;
        return m_plan.m_hasPartition ? m_plan.m_end : std::max(seam, m_plan.m_end);
    }

    void addBulkhead() {
        const float half = m_plan.m_half;
        const float along = m_plan.m_bulkhead;
        std::array<Vec3, BULKHEAD_POINTS> low{};
        std::array<Vec3, BULKHEAD_POINTS> high{};
        for (std::size_t point = 0; point < BULKHEAD_POINTS; ++point) {
            const float across = std::lerp(-half, half, static_cast<float>(point) / (BULKHEAD_POINTS - 1));
            low[point] = {across, m_frame.m_sill, along};
            high[point] = {across, m_hull.coverHeight(across, along) - BULKHEAD_BELOW, along};
        }
        const Dress carpet = dressOf(CabinPattern::CARPET);
        m_body.addStrip(low, high, {0.0f, 0.0f, 1.0f}, {Finish::UNDERBODY}, BAY_SHADE);
        for (std::size_t point = 0; point < BULKHEAD_POINTS; ++point) {
            low[point].z -= BULKHEAD_THICK;
            high[point].z -= BULKHEAD_THICK;
        }
        m_body.addStrip(low, high, {0.0f, 0.0f, -1.0f}, carpet, WALL_SHADE);
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 foot{side * half, m_plan.m_floor, along};
            const Vec3 behind{side * half, m_plan.m_floor, m_frame.m_doorSeams[0] - FOOTWELL_OVERLAP};
            const Vec3 above{side * half, high.front().y, along};
            addPlate(foot, behind, above, {-side, 0.0f, 0.0f}, carpet, WALL_SHADE);
        }
        const Axle& axle = m_frame.frontAxle();
        const float archEnd = axle.m_along - m_frame.m_archRadius - 0.035f;
        if (archEnd > along) {
            return;
        }
        const float inner = axle.m_across - 0.5f * m_frame.frontAxle().m_tyreWidth - 0.180f;
        const float top = m_frame.frontAxle().m_wheelRadius + m_frame.m_archRadius + 0.03f;
        for (const float side : {-1.0f, 1.0f}) {
            m_body.addBox(
                {side * 0.5f * (inner + half), 0.5f * (m_plan.m_floor + top), 0.5f * (archEnd + along)},
                {0.5f * (half - inner), 0.5f * (top - m_plan.m_floor), 0.5f * (along - archEnd)},
                m_detail.m_hasTrifles ? 0.030f : 0.0f,
                2,
                carpet,
                {},
                WALL_SHADE);
        }
    }

    /// The posts in front of, between and behind the doors, up to the waist, and the one between them up to the roof.
    void addPosts() {
        const float inner = m_plan.m_half - 0.022f;
        for (std::size_t seam = 0; seam < m_frame.m_doorSeams.size(); ++seam) {
            const float along = m_frame.m_doorSeams[seam];
            if (seam > 0 && along == m_frame.m_doorSeams[seam - 1]) {
                continue;
            }
            const float waist = m_hull.wall(m_hull.aroundAt(along), 1.0f).m_position.y - 0.015f;
            std::vector<PostRow> rows;
            for (const float share : evenly(0.0f, 1.0f, 5)) {
                const float high = std::lerp(m_plan.m_floor, waist, share);
                rows.push_back({{m_hull.insideAt(along, high) - POST_BEHIND, high, along}, inner});
            }
            if (seam == 1) {
                const Curve window = BodySeams::of(m_frame, m_hull, m_cabin).m_windowMiddle;
                for (const float up : evenly(0.08f, 0.98f, 5)) {
                    const Vec3 at = m_cabin.wall(window.at(up), up).m_position;
                    rows.push_back({at - Vec3{POST_BEHIND + 0.004f, 0.0f, 0.0f}, at.x - 0.050f});
                }
            }
            addPost(rows);
        }
    }

    /// A place up a post: the middle of its outer side, and how far from the middle of the vehicle its inner side is.
    struct PostRow {
        Junk::Core::Vec3 m_outer{};
        float m_inner = 0.0f;
    };

    /// Adds a post at both sides, from its foot upwards.
    void addPost(const std::vector<PostRow>& rows) {
        constexpr float HALF_LONG = 0.040f;
        constexpr std::array<std::array<float, 2>, 6> SECTION{
            {{1.0f, 1.0f}, {0.25f, 1.0f}, {0.0f, 0.70f}, {0.0f, -0.70f}, {0.25f, -1.0f}, {1.0f, -1.0f}}};
        MeshDraft post;
        const auto place = [&](std::size_t column, std::size_t row) {
            const PostRow& at = rows[rows.size() - 1 - row];
            const auto [out, ahead] = SECTION[column];
            const float across = std::lerp(std::min(at.m_inner, at.m_outer.x), at.m_outer.x, out);
            return SheetPoint{{across, at.m_outer.y, at.m_outer.z + ahead * HALF_LONG}, {}, {}, 0.6f};
        };
        post.add(Loft(SECTION.size(), rows.size(), place).whole(), dressOf(CabinPattern::PLASTIC));
        m_body.append(post);
        m_body.appendMirrored(post);
    }

    [[nodiscard]] SeatPlan frontSeat(const Vec3& hips) const {
        const CabinKind kind = m_plan.m_kind;
        const float bolster = kind == CabinKind::SPORT    ? 0.062f
                              : kind == CabinKind::RUGGED ? 0.032f
                              : kind == CabinKind::CAB    ? 0.022f
                                                          : 0.040f;
        return {
            .m_hips = hips,
            .m_halfWide = m_plan.m_seatHalf,
            .m_lean = m_plan.m_frontLean,
            .m_tall = m_plan.m_backHeight,
            .m_bolster = bolster,
            .m_floor = m_plan.m_floor};
    }

    void addSeats() {
        addSeat(m_body, frontSeat(m_plan.m_driver), m_detail);
        SeatPlan passenger = frontSeat(m_plan.m_passenger);
        if (m_plan.m_kind == CabinKind::CAB) {
            const float outer = std::abs(passenger.m_hips.x) + m_plan.m_seatHalf;
            const float inner = std::abs(m_plan.m_driver.x) - m_plan.m_seatHalf - 0.045f;
            passenger.m_halfWide = 0.5f * (outer + inner);
            passenger.m_hips.x = -m_plan.m_side * 0.5f * (outer - inner);
            passenger.m_headRests = 2;
        }
        addSeat(m_body, passenger, m_detail);
        if (!m_plan.m_hasBackSeat) {
            return;
        }
        constexpr float OUTER = 0.385f;
        constexpr float MIDDLE = 0.215f;
        SeatPlan back = frontSeat(m_plan.m_backSeat);
        back.m_lean = m_plan.m_backLean;
        back.m_isApart = false;
        for (const float side : {-1.0f, 0.0f, 1.0f}) {
            back.m_halfWide = (side == 0.0f ? MIDDLE : OUTER) * m_plan.m_backReach;
            back.m_bolster = side == 0.0f ? 0.004f : 0.020f;
            back.m_hips = m_plan.m_backSeat + Vec3{side * (1.0f - OUTER) * m_plan.m_backReach, 0.0f, 0.0f};
            addSeat(m_body, back, m_detail);
        }
        const float high = 0.5f * (m_plan.m_backSeat.y - 0.15f - m_plan.m_floor);
        if (high > 0.01f) {
            m_body.addBox(
                {0.0f, m_plan.m_floor + high, m_plan.m_backSeat.z + 0.02f},
                {m_plan.m_backReach, high, 0.255f},
                0.0f,
                1,
                dressOf(CabinPattern::CARPET),
                {},
                FLOOR_SHADE);
        }
    }

    /// The wall behind the seats, up to the waist.
    void addRearWall() {
        std::vector<Vec3> left;
        std::vector<Vec3> right;
        if (m_frame.m_rear == RearKind::BOOT) {
            const float top = m_frame.m_waist.at(m_plan.m_end) - 0.02f;
            left = {{m_plan.m_half, m_plan.m_floor, m_plan.m_end}, {m_plan.m_half, top, m_plan.m_end}};
        } else {
            left = sectionAt(m_plan.m_end, m_plan.m_floor, 0.006f);
            left.resize(BOARDS + 1);
            addWindowFoot(left, m_plan.m_end);
        }
        for (const Vec3& point : left) {
            right.push_back({-point.x, point.y, point.z});
        }
        m_body.addStrip(left, right, {0.0f, 0.0f, 1.0f}, dressOf(CabinPattern::CARPET), WALL_SHADE);
    }

    /// The boot under a lid, with the shelf below the rear window.
    void addBoot() {
        const Dress carpet = dressOf(CabinPattern::CARPET);
        const float half = m_plan.m_half;
        const float end = m_plan.m_end;
        const float top = m_frame.m_waist.at(end) - 0.05f;
        const float shelfFront = m_plan.m_hasBackSeat ? m_plan.m_backSeat.z - 0.36f : m_plan.m_driver.z - 0.45f;
        addPlate(
            {-half, top, shelfFront},
            {half, top, shelfFront},
            {-half, top, end},
            UP,
            dressOf(CabinPattern::PLASTIC),
            0.8f);
        const float bootEnd = m_frame.m_hullTail + 0.10f;
        if (end - bootEnd < SHORTEST_BOOT) {
            return;
        }
        const float floor = m_plan.m_floor + 0.06f;
        const float narrowEnd = m_hull.insideAt(bootEnd, floor) - FLOOR_ROOM;
        const float narrow = std::min(m_plan.m_besideWheels, narrowEnd);
        addPlate({-narrow, floor, end}, {narrow, floor, end}, {-narrow, floor, bootEnd}, UP, carpet, 0.4f);
        addPlate(
            {-narrowEnd, floor, bootEnd},
            {narrowEnd, floor, bootEnd},
            {-narrowEnd, floor + 0.30f, bootEnd},
            {0.0f, 0.0f, 1.0f},
            carpet,
            0.4f);
        addPlate({-half, floor, end}, {half, floor, end}, {-half, top, end}, {0.0f, 0.0f, -1.0f}, carpet, 0.3f);
        for (const float side : {-1.0f, 1.0f}) {
            addPlate(
                {side * narrow, floor, end},
                {side * narrow, floor, bootEnd},
                {side * narrow, top - 0.06f, end},
                {-side, 0.0f, 0.0f},
                carpet,
                0.4f);
        }
    }

    /// How high the lower edge of what closes the rear is.
    [[nodiscard]] float rearSill() const {
        return m_hull.wall(3.0f, Hull::BUMPER_TOP).m_position.y;
    }

    /// How far the room beside the wheels reaches to each side at `along` and `height`.
    [[nodiscard]] float besideAt(float along, float height) const {
        return std::min({m_plan.m_half, m_plan.m_besideWheels, m_hull.insideAt(along, height) - FLOOR_ROOM});
    }

    /// The panels at both sides between two places along the vehicle, which hide the wheels: upright from `floor`, and
    /// then outwards under the windows.
    void addSides(float front, float end, float floor) {
        const Dress plastic = dressOf(CabinPattern::PLASTIC);
        const Vec3 wheel = m_frame.wheelMiddle(m_frame.m_axleCount - 1, true);
        std::vector<float> stations = evenly(std::min(front - 0.03f, wheel.z + m_frame.m_archRadius + 0.03f), end, 4);
        stations.insert(stations.begin(), front);
        for (const float side : {-1.0f, 1.0f}) {
            std::vector<Vec3> foot;
            std::vector<Vec3> ledge;
            std::vector<Vec3> edge;
            for (const float along : stations) {
                const float high = m_frame.m_waist.at(along) - COVER_BELOW;
                const float beside = besideAt(along, floor);
                const float outer = std::max(m_hull.insideAt(along, high) - 0.006f, beside);
                const float inner = along == front ? outer - 0.02f : beside;
                foot.push_back({side * inner, floor, along});
                ledge.push_back({side * inner, high, along});
                edge.push_back({side * outer, high + 0.030f, along});
            }
            m_body.addStrip(foot, ledge, {-side, 0.0f, 0.0f}, dressOf(CabinPattern::CARPET), WALL_SHADE);
            m_body.addStrip(ledge, edge, UP, plastic, 0.75f);
            const Vec3 below{edge.back().x, floor, edge.back().z};
            m_body.addStrip(
                std::array{foot.back(), ledge.back()},
                std::array{below, edge.back()},
                {0.0f, 0.0f, -1.0f},
                plastic,
                WALL_SHADE);
        }
    }

    /// A room for luggage under a tailgate: its floor, its sides and a cover over it.
    void addLuggageRoom() {
        const Dress carpet = dressOf(CabinPattern::CARPET);
        const float front = m_plan.m_hasBackSeat ? m_plan.m_backSeat.z - 0.24f : m_plan.m_driver.z - 0.40f;
        const float end = m_plan.m_end;
        const float floor = std::max(rearSill() - 0.070f, m_plan.m_floor + 0.02f);
        const float seam = floorEnd();
        const auto across = [&](float along, float high) {
            const float wide = along > front ? besideAt(along, m_plan.m_floor) : besideAt(along, floor);
            return std::array{Vec3{-wide, high, along}, Vec3{wide, high, along}};
        };
        if (seam > front + 0.005f) {
            m_body.addStrip(across(seam, m_plan.m_floor), across(front, m_plan.m_floor), UP, carpet, FLOOR_SHADE);
        }
        m_body.addStrip(across(front, m_plan.m_floor), across(front, floor), {0.0f, 0.0f, 1.0f}, carpet, FLOOR_SHADE);
        m_body.addStrip(across(front, floor), across(end, floor), UP, carpet, FLOOR_SHADE);
        m_body.addStrip(across(end, floor), across(end, rearSill() + 0.010f), {0.0f, 0.0f, 1.0f}, carpet, WALL_SHADE);
        const auto sill = across(end, rearSill() + 0.010f);
        const Vec3 back{0.0f, 0.0f, m_frame.m_hullTail + 0.030f - end};
        m_body.addStrip(sill, std::array{sill[0] + back, sill[1] + back}, UP, {Finish::TRIM}, WALL_SHADE);
        addSides(seam, end, m_plan.m_floor);
        addRearPosts();

        std::vector<Vec3> left;
        std::vector<Vec3> right;
        for (const float along : evenly(m_plan.m_backSeat.z - 0.40f, end + 0.05f, 3)) {
            const float wide = besideAt(along, m_plan.m_floor) + 0.020f;
            const float high = m_frame.m_waist.at(along) - COVER_BELOW + 0.006f;
            left.push_back({wide, high, along});
            right.push_back({-wide, high, along});
        }
        m_body.addStrip(left, right, UP, carpet, 0.7f);
        m_body.addStrip(left, right, -UP, carpet, 0.3f);
    }

    /// How many boards there are up to the waist.
    static constexpr std::size_t BOARDS = 6;

    /// The outline of the room inside the body across the vehicle at `along`, from the floor up its left side to the
    /// middle of the roof.
    [[nodiscard]] std::vector<Vec3> sectionAt(float along, float floor, float inside) const {
        std::vector<Vec3> outline;
        const float waist = m_hull.wall(m_hull.aroundAt(along), 1.0f).m_position.y;
        for (const float share : evenly(0.0f, 1.0f, BOARDS)) {
            const float high = std::lerp(floor, waist, share);
            outline.push_back({m_hull.insideAt(along, high) - inside, high, along});
        }
        const Curve around = m_cabin.upright(along, along);
        for (const float up : {0.10f, 0.35f, 0.60f, 0.80f, 0.95f, 1.0f}) {
            const Vec3 at = m_cabin.wall(around.at(up), up).m_position;
            outline.push_back({at.x - inside, at.y - (up > 0.9f ? 0.02f : 0.0f), along});
        }
        for (const float share : {0.7f, 0.35f, 0.0f}) {
            const float across = share * outline.back().x;
            outline.push_back({across, m_cabin.roof(across, along).m_position.y - 0.028f, along});
        }
        return outline;
    }

    /// Leads `section` on over the edge of the metal under the windows to the lining above that.
    void addWindowFoot(std::vector<Vec3>& section, float along) const {
        const float around = m_hull.aroundAt(along);
        const Vec3 ledge = m_hull.coverTowards(around, 1.0f - LEDGE).m_position;
        const Vec3 above = m_cabin.wall(m_cabin.upright(along, along).at(0.09f), 0.09f).m_position;
        const float inner = std::min(ledge.x - 0.006f, above.x - 0.010f);
        section.push_back({inner, ledge.y - 0.012f, along});
        section.push_back({inner, ledge.y + 0.004f, along});
        section.push_back({above.x - 0.010f, above.y, along});
    }

    /// The wall between the seats and the cargo.
    void addPartition() {
        constexpr float THICK = 0.012f;
        for (const float ahead : {-1.0f, 1.0f}) {
            std::vector<Vec3> outline = sectionAt(m_plan.m_end + ahead * THICK, m_plan.m_floor, 0.016f);
            outline.pop_back();
            std::vector<Vec3> other;
            for (const Vec3& point : outline) {
                other.push_back({-point.x, point.y, point.z});
            }
            m_body.addStrip(outline, other, {0.0f, 0.0f, ahead}, dressOf(CabinPattern::PLASTIC), 0.6f);
        }
    }

    /// What covers the corners of the body at both sides of what opens at the rear, up to the waist.
    void addRearPosts() {
        constexpr float WIDE = 0.045f;
        constexpr float LONG = 0.120f;
        constexpr std::array<std::array<float, 2>, 5> SECTION{
            {{0.0f, 0.0f}, {0.75f, 0.0f}, {1.0f, 0.10f}, {1.0f, 1.0f}, {0.0f, 1.0f}}};
        const float edge = BodySeams::of(m_frame, m_hull, m_cabin).m_lidEdge;
        const Vec3 ledge = m_hull.coverTowards(edge, 1.0f - LEDGE).m_position;
        const std::vector<float> rows = evenly(Hull::BUMPER_TOP, 1.0f, 6);
        const std::size_t top = rows.size() - 1;
        MeshDraft post;
        const auto place = [&](std::size_t column, std::size_t row) {
            const Vec3 wall = m_hull.wall(edge, rows[row]).m_position;
            const auto [inwards, ahead] = SECTION[column];
            const float inner = std::min(wall.x - WIDE, ledge.x - 0.004f);
            const float high = row == top ? ledge.y - 0.006f : wall.y;
            return SheetPoint{
                {std::lerp(wall.x - 0.004f, inner, inwards), high, wall.z + POST_BEHIND + ahead * LONG}, {}, {}, 0.6f};
        };
        const Loft loft(SECTION.size(), rows.size(), place);
        const Dress plastic = dressOf(CabinPattern::PLASTIC);
        post.add(loft.whole(), plastic);
        post.addStrip(
            std::array{loft.at(0, top).m_position, loft.at(1, top).m_position, loft.at(2, top).m_position},
            std::array{loft.at(4, top).m_position, loft.at(3, top).m_position, loft.at(3, top).m_position},
            UP,
            plastic,
            0.6f);
        m_body.append(post);
        m_body.appendMirrored(post);
    }

    /// Boards along both sides from `floor` up to the windows, between two places along the vehicle.
    void addBoards(float front, float end, float floor, Dress dress) {
        std::vector<std::vector<Vec3>> sections;
        for (const float along : evenly(front, end, end < front - 1.0f ? 8 : 1)) {
            std::vector<Vec3> section = sectionAt(along, floor, BOARD);
            section.resize(BOARDS + 1);
            addWindowFoot(section, along);
            sections.push_back(section);
        }
        for (const float side : {-1.0f, 1.0f}) {
            const auto lineAt = [&](std::size_t point) {
                std::vector<Vec3> line;
                for (const std::vector<Vec3>& section : sections) {
                    line.push_back(section[point] * Vec3{side, 1.0f, 1.0f});
                }
                return line;
            };
            for (std::size_t point = 0; point + 1 < sections.front().size(); ++point) {
                const Vec3 facing{-side, point < BOARDS + 2 ? 0.0f : 1.0f, 0.0f};
                m_body.addStrip(lineAt(point), lineAt(point + 1), facing, dress, 0.6f);
            }
        }
    }

    /// The room for the cargo of a van: a floor of wood as high as the doors begin, boards along its sides, and boxes
    /// over the wheels.
    void addCargoRoom() {
        const Dress wood = dressOf(CabinPattern::PLYWOOD);
        const float front = m_plan.m_end - 0.012f;
        const float end = m_frame.m_hullTail + 0.135f;
        const float floor = rearSill() + 0.010f;
        std::vector<Vec3> left;
        std::vector<Vec3> right;
        for (const float along : {front, 0.5f * (front + end), end, m_frame.m_hullTail + 0.030f}) {
            const float wide = m_hull.insideAt(along, floor) - 0.030f;
            left.push_back({wide, floor, along});
            right.push_back({-wide, floor, along});
        }
        m_body.addStrip(left, right, UP, wood, 0.6f);
        addBoards(front, end, floor, wood);
        addRearPosts();
        for (const bool isLeft : {false, true}) {
            const Vec3 wheel = m_frame.wheelMiddle(m_frame.m_axleCount - 1, isLeft);
            const float outer = m_hull.insideAt(wheel.z, wheel.y) - 0.5f * BOARD;
            const float high = wheel.y + m_frame.m_archRadius + 0.03f;
            const float middle = 0.5f * (m_plan.m_besideWheels + outer);
            m_body.addBox(
                {isLeft ? middle : -middle, 0.5f * (floor + high), wheel.z},
                {0.5f * (outer - m_plan.m_besideWheels), 0.5f * (high - floor), m_frame.m_archRadius + 0.05f},
                m_detail.m_hasTrifles ? 0.040f : 0.0f,
                2,
                dressOf(CabinPattern::PLASTIC),
                {},
                0.7f);
        }
    }

    const VehicleFrame& m_frame;
    const Hull& m_hull;
    const Cabin& m_cabin;
    const ShapeDetail& m_detail;
    InteriorPlan m_plan{};
    ShapeDraft& m_draft;
    MeshDraft& m_body;
};

}  // namespace

void addInterior(
    const VehicleRecipe& recipe,
    const VehicleFrame& frame,
    const Hull& hull,
    const Cabin& cabin,
    const ShapeDetail& detail,
    ShapeDraft& draft) {
    if (detail.m_hasInterior) {
        InteriorBuilder(recipe, frame, hull, cabin, detail, draft).build();
    }
}

}  // namespace MakersDozen::Vehicles
