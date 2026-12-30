#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "BoatBodies.h"
#include "Pod.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

/// How many planks each side has, how thick they are and how far they lap over each other.
constexpr std::size_t PLANKS = 7;
constexpr float PLANK = 0.012f;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};

/// Builds a boat of lapped planks around ribs.
class RowingBoat final {
public:
    explicit RowingBoat(BoatDraft& boat) :
            m_boat(boat),
            m_plan(boat.m_plan),
            m_hull(boat.m_plan.m_hull),
            m_body(boat[Part::BODY]),
            m_isNear(boat.m_detail.m_hasMarks),
            m_isVarnished(boat.m_recipe.m_hullSkin == HullSkin::VARNISHED) {
    }

    void build() {
        addPlanks();
        addLining();
        addGunwales();
        addStern();
        addStem();
        if (m_boat.m_detail.m_isFar) {
            addBenches(0);
        } else {
            addRibs();
            addBoards();
            addBenches(m_boat.m_detail.m_edgeSteps);
        }
        addOars();
        addRope();
    }

private:
    [[nodiscard]] Dress outside() const {
        return m_isVarnished ? wood(Wood::MAHOGANY) : Dress{Finish::PAINT};
    }

    [[nodiscard]] Dress inside() const {
        return m_isVarnished ? wood(Wood::MAHOGANY) : Dress{Finish::CARGO};
    }

    /// The point of the inside at the height `up`, `place` ahead of the middle of the boat.
    [[nodiscard]] Vec3 wallAt(float up, float place) const {
        const float half =
            std::min(m_hull.halfWidthAt(up, place) - m_plan.m_shell, m_hull.halfWidthAt(up - m_plan.m_shell, place));
        return {std::max(half, 0.0f), up, place};
    }

    void addPlanks() {
        const bool isLapped = !m_boat.m_detail.m_isFar;
        const std::size_t planks = isLapped ? PLANKS : 1;
        for (std::size_t plank = 0; plank < planks; ++plank) {
            const float first = static_cast<float>(plank) / static_cast<float>(planks);
            const float last = static_cast<float>(plank + 1) / static_cast<float>(planks);
            const float proud = isLapped && plank + 1 < planks ? PLANK : 0.0f;
            m_hull.addSides(
                m_body,
                {.m_along = m_boat.pieces(26, 8),
                 .m_around = isLapped ? 1U : 4U,
                 .m_first = first,
                 .m_last = last,
                 .m_dress = outside(),
                 .m_proud = {0.0f, proud}});
            if (proud > 0.0f && m_isNear) {
                addLap(last);
            }
        }
    }

    /// The edge beneath the plank that ends at `around`.
    void addLap(float around) {
        addBothSides(m_body, [&](MeshDraft& side) {
            std::vector<Vec3> outer;
            std::vector<Vec3> inner;
            for (const float along : evenly(0.0f, 1.0f, m_boat.pieces(26, 8))) {
                const SheetPoint face = m_hull.faceAt(along, around);
                outer.push_back(face.m_position + face.m_normal * PLANK);
                inner.push_back(face.m_position);
            }
            side.addStrip(outer, inner, {0.0f, -1.0f, 0.0f}, outside(), 0.35f);
        });
    }

    void addLining() {
        m_hull.addLining(
            m_body,
            {.m_along = m_boat.pieces(22, 7),
             .m_around = m_boat.pieces(8, 2),
             .m_rear = 0.012f,
             .m_front = 0.975f,
             .m_thickness = m_plan.m_shell,
             .m_floor = m_plan.m_floor - 0.02f,
             .m_sides = inside(),
             .m_bottom = inside()});
    }

    void addGunwales() {
        const std::array profile{
            Vec2{-0.034f, -0.022f},
            Vec2{0.020f, -0.022f},
            Vec2{0.024f, 0.0f},
            Vec2{0.016f, 0.020f},
            Vec2{-0.030f, 0.020f}};
        const std::vector<Vec3> line = alongSheer(m_boat, 0.0f, 1.0f, m_boat.pieces(26, 8), 0.0f, 0.008f);
        const Dress dress = m_isVarnished ? wood(Wood::SPRUCE) : wood(Wood::MAHOGANY);
        if (!m_boat.m_detail.m_hasRods) {
            return;
        }
        addBothSides(m_body, [&](MeshDraft& side) { addMoulding(side, line, profile, dress); });
        const float front = m_hull.sheer(1.0f).z;
        const auto edgeAt = [&](float back) { return m_boat.sheer(front - back, 0.02f).x; };
        const Outline hook{
            {0.0f, front - 0.01f, 0.0f},
            {-edgeAt(0.10f), front - 0.10f, 0.0f},
            {-edgeAt(0.30f), front - 0.30f, 0.01f},
            {0.0f, front - 0.17f, 0.04f},
            {edgeAt(0.30f), front - 0.30f, 0.01f},
            {edgeAt(0.10f), front - 0.10f, 0.0f}};
        addSlab(m_body, m_boat.m_detail, hook, m_boat.sheer(front - 0.15f).y + 0.022f, 0.030f, dress);
        if (!m_isNear) {
            return;
        }
        const std::array inner{
            Vec2{-0.012f, -0.016f}, Vec2{0.008f, -0.016f}, Vec2{0.008f, 0.012f}, Vec2{-0.012f, 0.012f}};
        const std::vector<Vec3> clamp = alongSheer(m_boat, 0.02f, 0.94f, m_boat.pieces(22, 8), 0.034f, -0.055f);
        addBothSides(m_body, [&](MeshDraft& side) { addMoulding(side, clamp, inner, dress, 0.8f); });
    }

    void addStern() {
        const Dress dress = m_isVarnished ? wood(Wood::MAHOGANY) : wood(Wood::SPRUCE);
        m_hull.addStern(m_body, m_boat.pieces(12, 4), dress);
        const Vec3 corner = m_hull.sheer(0.0f);
        const std::array cap{
            corner + LEFT * 0.015f, Vec3{0.0f, corner.y + 0.035f, corner.z}, mirrored(corner) - LEFT * 0.015f};
        const std::array profile{
            Vec2{-0.024f, -0.028f}, Vec2{0.022f, -0.028f}, Vec2{0.018f, 0.018f}, Vec2{-0.020f, 0.018f}};
        const std::vector<Vec3> line = smoothLine(cap, m_boat.pieces(6, 1));
        addMoulding(m_body, line, profile, wood(m_isVarnished ? Wood::SPRUCE : Wood::MAHOGANY));
        std::vector<Vec3> crown;
        std::vector<Vec3> chord;
        for (const float share : evenly(0.0f, 1.0f, m_boat.pieces(8, 2))) {
            const float aside = corner.x * (1.0f - 2.0f * share);
            crown.push_back({aside, corner.y + 0.035f * 4.0f * share * (1.0f - share), corner.z});
            chord.push_back({aside, corner.y, corner.z});
        }
        m_body.addStrip(crown, chord, {0.0f, 0.0f, -1.0f}, dress);
        if (!m_isNear) {
            return;
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            const Vec3 knee = corner + Vec3{-0.055f, -0.012f, 0.085f};
            side.addBox(
                knee, {0.030f, 0.012f, 0.070f}, 0.006f, 1, dress, Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, -0.7f));
        });
    }

    void addStem() {
        std::vector<Vec3> line;
        for (const float around : evenly(0.0f, 1.0f, m_boat.pieces(14, 5))) {
            const Vec3 at = m_hull.at(1.0f, around);
            line.push_back({0.0f, at.y, at.z});
        }
        const Dress dress = wood(Wood::MAHOGANY);
        std::vector<PodCut> post{{line.front() + Vec3{0.0f, 0.055f, 0.004f}, 0.020f, 0.030f, 0.030f, 4.0f}};
        for (const Vec3& at : line) {
            post.push_back({at, 0.020f, 0.030f, 0.030f, 4.0f});
        }
        std::ranges::reverse(post);
        Pod(post).addTo(
            m_body,
            {.m_along = post.size(), .m_around = m_boat.pieces(12, 4), .m_dress = m_isVarnished ? dress : outside()});
        std::vector<Vec3> keel;
        for (const float along : evenly(0.0f, 0.97f, m_boat.pieces(14, 5))) {
            keel.push_back(m_hull.at(along, 1.0f));
        }
        const std::array profile{
            Vec2{-0.014f, -0.045f}, Vec2{0.014f, -0.045f}, Vec2{0.016f, 0.010f}, Vec2{-0.016f, 0.010f}};
        addMoulding(m_body, keel, profile, m_isVarnished ? dress : outside());
        const Vec3 aft = m_hull.at(0.0f, 1.0f);
        const Vec3 deep = m_hull.at(0.22f, 1.0f);
        const Outline skeg{
            {aft.z, aft.y + 0.01f, 0.0f}, {deep.z, deep.y + 0.01f, 0.0f}, {aft.z + 0.01f, deep.y - 0.05f, 0.02f}};
        addPlate(m_body, m_boat.m_detail, {0.010f, 0.0f, 0.0f}, skeg, {}, 0.020f, m_isVarnished ? dress : outside());
        if (m_isNear) {
            const Vec3 ring = m_hull.sheer(1.0f) + Vec3{0.0f, -0.07f, 0.02f};
            addBolt(m_body, m_boat.m_detail, ring, {0.0f, 0.0f, 1.0f}, 0.020f, {Finish::BRIGHT});
        }
    }

    void addRibs() {
        if (!m_isNear) {
            return;
        }
        const std::size_t ribs = m_boat.m_detail.m_hasTrifles ? 11 : 7;
        addBothSides(m_body, [&](MeshDraft& side) {
            for (const float along : evenly(0.08f, 0.90f, ribs)) {
                const float place = m_hull.sheer(along).z;
                const float top = m_hull.sheer(along).y - 0.03f;
                const float keel = m_hull.bottomAt(0.02f, place) + m_plan.m_shell + 0.004f;
                const float bottom = std::max(m_plan.m_floor - 0.02f, keel);
                std::vector<Vec3> line;
                for (const float share : evenly(0.0f, 1.0f, m_boat.pieces(7, 3))) {
                    const float up = std::lerp(top, bottom, share);
                    const Vec3 at = wallAt(up, place);
                    line.push_back(at - LEFT * 0.004f);
                }
                std::ranges::reverse(line);
                side.addTube(line, 0.011f, 4, inside(), 0.75f);
            }
        });
    }

    void addBoards() {
        const float height = m_plan.m_floor;
        const float width = 0.118f;
        for (int board = -2; board <= 2; ++board) {
            const float aside = 0.130f * static_cast<float>(board);
            const auto endAt = [&](float from, float step) {
                float place = from;
                while (std::abs(place) < 1.7f &&
                       m_hull.halfWidthAt(height, place) - m_plan.m_shell > std::abs(aside) + 0.5f * width) {
                    place += step;
                }
                return place - step;
            };
            const float rear = std::max(endAt(-0.2f, -0.05f), m_hull.at(0.0f, 1.0f).z + 0.10f);
            const float front = std::min(endAt(-0.2f, 0.05f), 1.05f);
            m_body.addBox(
                {aside, height - 0.008f, 0.5f * (rear + front)},
                {0.5f * width, 0.009f, 0.5f * (front - rear)},
                0.0f,
                0,
                wood(Wood::BOARDS),
                {},
                0.75f);
        }
        if (m_isNear) {
            for (const float place : {-0.75f, 0.05f, 0.80f}) {
                m_body.addBox(
                    {0.0f, height - 0.024f, place}, {0.26f, 0.010f, 0.022f}, 0.0f, 0, wood(Wood::MAHOGANY), {}, 0.4f);
            }
        }
    }

    /// A bench across the boat at `place`, `deep` along it.
    void addBench(float place, float up, float deep, std::size_t steps) {
        const float half = std::min(wallAt(up, place - 0.5f * deep).x, wallAt(up, place + 0.5f * deep).x) + 0.010f;
        m_body.addBox({0.0f, up - 0.012f, place}, {half, 0.012f, 0.5f * deep}, 0.006f, steps, wood(Wood::MAHOGANY));
        if (!m_isNear) {
            return;
        }
        for (const float side : {-1.0f, 1.0f}) {
            m_body.addBox(
                {side * (half - 0.050f), up + 0.045f, place},
                {0.012f, 0.052f, 0.030f},
                0.008f,
                1,
                wood(Wood::MAHOGANY));
        }
        m_body.addBox(
            {0.0f, 0.5f * (up + m_plan.m_floor) - 0.012f, place},
            {0.020f, 0.5f * (up - m_plan.m_floor), 0.030f},
            0.004f,
            1,
            wood(Wood::MAHOGANY),
            {},
            0.7f);
    }

    void addBenches(std::size_t steps) {
        const float up = m_plan.m_floor + 0.27f;
        const float scale = m_hull.sheer(1.0f).z / 1.85f;
        addBench(0.12f * scale, up, 0.23f, steps);
        addBench(0.98f * scale, up + 0.03f, 0.22f, steps);
        const float rear = m_hull.at(0.0f, 0.5f).z;
        const float place = rear + 0.22f;
        const float half = wallAt(up, place - 0.10f).x + 0.012f;
        const Outline seat{
            {half, rear + 0.02f, 0.0f},
            {wallAt(up, place + 0.20f).x + 0.012f, place + 0.20f, 0.02f},
            {0.30f, place + 0.24f, 0.06f},
            {0.0f, place + 0.18f, 0.10f},
            {-0.30f, place + 0.24f, 0.06f},
            {-wallAt(up, place + 0.20f).x - 0.012f, place + 0.20f, 0.02f},
            {-half, rear + 0.02f, 0.0f}};
        addSlab(m_body, m_boat.m_detail, seat, up, 0.022f, wood(Wood::MAHOGANY));
    }

    void addOars() {
        const Vec3& lock = m_plan.m_rowlock;
        const float gauge = lock.x;
        const float length = m_plan.m_oarLength;
        const float inboard = std::min(0.29f * length, gauge - 0.05f);
        const float lean = std::asin(std::clamp((lock.y - 0.10f) / (length - inboard - 0.35f), 0.0f, 0.5f));
        const Vec3 out{std::cos(lean), -std::sin(lean), 0.0f};
        const Dress shaft = wood(Wood::SPRUCE);
        const Vec3 grip = lock - out * inboard;
        const Vec3 throat = lock + out * (length - inboard - 0.62f);
        const Vec3 tip = lock + out * (length - inboard);
        MeshDraft& left = m_boat[Part::OAR_LEFT];
        left.addTube(
            std::array{grip, grip + out * 0.13f, grip + out * 0.16f, lock, throat},
            std::array{0.016f, 0.016f, 0.024f, 0.026f, 0.017f},
            m_boat.pieces(12, 4),
            shaft);
        const auto cut = [&](float share, float wide, float thick) {
            return PodCut{throat + (tip - throat) * share, thick, wide, wide, 2.6f};
        };
        const std::array blade{
            cut(-0.02f, 0.017f, 0.017f),
            cut(0.16f, 0.030f, 0.013f),
            cut(0.42f, 0.062f, 0.008f),
            cut(0.92f, 0.070f, 0.006f),
            cut(1.0f, 0.062f, 0.005f)};
        MeshDraft flat;
        std::vector<PodCut> upright;
        for (const PodCut& piece : blade) {
            const float reach = dot(piece.m_middle - lock, out);
            upright.push_back({{0.0f, 0.0f, reach}, piece.m_halfWide, piece.m_up, piece.m_down, piece.m_squareness});
        }
        Pod(upright).addTo(
            flat, {.m_along = m_boat.pieces(12, 4), .m_around = m_boat.pieces(12, 4), .m_dress = {Finish::CARGO}});
        const Quat aside = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, -lean) *
                           Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f * std::numbers::pi_v<float>);
        flat.place(aside, lock);
        left.append(flat);
        if (m_isNear) {
            addRod(left, lock - out * 0.05f, lock + out * 0.05f, {0.030f, 0.030f}, m_boat.pieces(12), own(0x4A3524));
        }
        m_boat[Part::OAR_RIGHT].appendMirrored(left);
        if (!m_isNear) {
            return;
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            const Vec3 foot = lock - Vec3{0.0f, 0.050f, 0.0f};
            side.addBox(foot - Vec3{0.0f, 0.012f, 0.0f}, {0.022f, 0.018f, 0.055f}, 0.006f, 1, wood(Wood::MAHOGANY));
            const std::array horns{
                lock + Vec3{0.0f, 0.040f, -0.046f},
                lock + Vec3{0.0f, -0.010f, -0.040f},
                lock + Vec3{0.0f, -0.036f, 0.0f},
                lock + Vec3{0.0f, -0.010f, 0.040f},
                lock + Vec3{0.0f, 0.040f, 0.046f}};
            side.addTube(smoothLine(horns, m_boat.pieces(4, 2)), 0.007f, m_boat.pieces(8), {Finish::BRIGHT});
            addRod(side, foot, lock - Vec3{0.0f, 0.036f, 0.0f}, {0.008f, 0.008f}, m_boat.pieces(8), {Finish::BRIGHT});
        });
    }

    void addRope() {
        const float place = m_hull.sheer(0.86f).z;
        addCoil(m_boat, m_body, {0.0f, m_plan.m_floor + 0.265f + 0.04f, 0.98f * m_hull.sheer(1.0f).z / 1.85f}, 0.085f);
        if (m_boat.m_detail.m_hasTrifles) {
            const Vec3 bow = m_hull.sheer(1.0f);
            const std::array rope{
                bow + Vec3{0.0f, -0.07f, 0.035f},
                bow + Vec3{0.05f, 0.03f, -0.03f},
                Vec3{0.10f, bow.y - 0.02f, place + 0.10f},
                Vec3{0.06f, m_plan.m_floor + 0.33f, 1.02f * bow.z / 1.85f}};
            m_body.addTube(smoothLine(rope, 6), 0.007f, 6, ROPE);
        }
    }

    BoatDraft& m_boat;
    const BoatPlan& m_plan;
    const BoatHull& m_hull;
    MeshDraft& m_body;
    bool m_isNear = false;
    bool m_isVarnished = false;
};

}  // namespace

void addRowingBoat(BoatDraft& boat) {
    RowingBoat(boat).build();
}

}  // namespace MakersDozen::Vehicles
