#include "CargoBody.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
/// How far the box is behind the cab, how high its floor is above the wheels and how high it is above the cab.
constexpr float BOX_GAP = 0.10f;
constexpr float BOX_FLOOR = 0.16f;
constexpr float BOX_ABOVE_CAB = 0.30f;
constexpr float WALL = 0.045f;
/// Half the thickness of the aluminium along the edges of the box, and how far it stands out of the walls.
constexpr float EDGE = 0.030f;
constexpr float EDGE_PROUD = 0.004f;
/// The steel frame around the doors: how wide its posts are, how high what is above and below the doors is, and how
/// deep it is.
constexpr float POST = 0.075f;
constexpr float HEADER = 0.115f;
constexpr float THRESHOLD = 0.075f;
constexpr float FRAME_DEPTH = 0.055f;
/// The doors: how thick they are, how far they stand out of the frame, and the gap around them.
constexpr float DOOR_THICK = 0.036f;
constexpr float DOOR_PROUD = 0.004f;
constexpr float DOOR_GAP = 0.006f;
constexpr float HINGE_BEHIND = 0.016f;
constexpr float HINGE_BESIDE = 0.004f;
constexpr std::size_t HINGES = 4;
/// The rods that lock the doors: where they are across a door, from the middle of the vehicle, and how far they and the
/// levers that turn them are behind it.
constexpr std::array RODS{0.17f, 0.76f};
constexpr float ROD_BEHIND = 0.030f;
constexpr float ROD_RADIUS = 0.0115f;
constexpr float LEVER = 0.17f;
/// How high the levers are, against the height of the doors.
constexpr std::array LEVER_AT{0.27f, 0.33f};
constexpr float INSIDE_SHADE = 0.55f;

/// Builds what a load box is made of, inside `m_draft`.
class CargoBuilder final {
public:
    CargoBuilder(const VehicleFrame& frame, const ShapeDetail& detail, ShapeDraft& draft) :
            m_frame(frame), m_detail(detail), m_draft(draft), m_box(cargoBoxOf(frame)), m_door(cargoDoorOf(frame)) {
    }

    void build() {
        if (m_detail.m_hasInterior) {
            addWalls();
            addEdges();
            addDoorFrame();
            addDoors();
        } else {
            addClosedBox();
        }
        addCarrier();
        if (m_detail.m_hasTrifles) {
            addRunningGear();
        }
    }

private:
    [[nodiscard]] MeshDraft& body() {
        return m_draft[Part::BODY].m_solid;
    }

    [[nodiscard]] float floor() const noexcept {
        return m_box.m_middle.y - m_box.m_half.y;
    }
    [[nodiscard]] float top() const noexcept {
        return m_box.m_middle.y + m_box.m_half.y;
    }
    [[nodiscard]] float front() const noexcept {
        return m_box.m_middle.z + m_box.m_half.z;
    }
    [[nodiscard]] float rear() const noexcept {
        return m_box.m_middle.z - m_box.m_half.z;
    }

    /// How far the edges of a box are rounded, which only the finest level shows.
    [[nodiscard]] float bevel(float radius) const noexcept {
        return m_detail.m_hasTrifles ? radius : 0.0f;
    }

    /// A plate with the corner `corner` that reaches as far as `along` and `up` and faces `facing`.
    void addPlate(const Vec3& corner, const Vec3& along, const Vec3& up, const Vec3& facing, Dress dress, float shade) {
        const std::array low{corner, corner + along};
        const std::array high{corner + up, corner + along + up};
        body().addStrip(low, high, facing, dress, shade);
    }

    /// The five closed sides of a box that is `inset` inside the load box and open at the rear, seen from outside where
    /// `out` is 1 and from inside where it is -1.
    void addSides(float inset, float out, float shade) {
        const Dress panel{Finish::CARGO};
        const Dress ground{out > 0.0f ? Finish::UNDERBODY : Finish::CABIN};
        const Vec3 half = m_box.m_half - Vec3{inset, inset, 0.0f};
        const float bottom = m_box.m_middle.y - half.y;
        const Vec3 along{0.0f, 0.0f, rear() + FRAME_DEPTH - front() + inset};
        const Vec3 up{0.0f, 2.0f * half.y, 0.0f};
        const Vec3 across{2.0f * half.x, 0.0f, 0.0f};
        const Vec3 corner{-half.x, bottom, front() - inset};
        addPlate(corner, along, up, {-out, 0.0f, 0.0f}, panel, shade);
        addPlate(corner + across, along, up, {out, 0.0f, 0.0f}, panel, shade);
        addPlate(corner + up, along, across, {0.0f, out, 0.0f}, panel, shade);
        addPlate(corner, along, across, {0.0f, -out, 0.0f}, ground, shade);
        addPlate(corner, across, up, {0.0f, 0.0f, out}, panel, shade);
    }

    void addWalls() {
        addSides(EDGE_PROUD, 1.0f, 1.0f);
        addSides(WALL, -1.0f, INSIDE_SHADE);
        if (!m_detail.m_hasTrifles) {
            return;
        }
        for (const float side : {-1.0f, 1.0f}) {
            for (const float up : {0.28f, 0.62f}) {
                body().addBox(
                    {side * (m_box.m_half.x - WALL - 0.006f), floor() + 2.0f * up * m_box.m_half.y, m_box.m_middle.z},
                    {0.006f, 0.045f, m_box.m_half.z - 0.08f},
                    0.0f,
                    1,
                    {Finish::STEEL},
                    {},
                    INSIDE_SHADE);
            }
        }
    }

    void addEdges() {
        const Vec3& half = m_box.m_half;
        const auto addEdge = [&](const Vec3& middle, const Vec3& size) {
            body().addBox(middle, size, bevel(0.016f), 1, {Finish::STEEL});
        };
        const float middle = 0.5f * (front() + rear() + FRAME_DEPTH);
        const float length = 0.5f * (front() - rear() - FRAME_DEPTH);
        for (const float side : {-1.0f, 1.0f}) {
            const float beside = side * (half.x - EDGE);
            addEdge({beside, top() - EDGE, middle}, {EDGE, EDGE, length});
            addEdge({beside, floor() + 1.6f * EDGE, middle}, {EDGE, 1.6f * EDGE, length});
            addEdge({beside, m_box.m_middle.y, front() - EDGE}, {EDGE, half.y, EDGE});
        }
        addEdge({0.0f, top() - EDGE, front() - EDGE}, {half.x, EDGE, EDGE});
        addEdge({0.0f, floor() + 1.6f * EDGE, front() - EDGE}, {half.x, 1.6f * EDGE, EDGE});
        for (const float side : {-1.0f, 1.0f}) {
            for (const float along : {-0.55f, 0.55f}) {
                const Vec3 lamp{side * (half.x + 0.002f), floor() + 1.6f * EDGE, middle + along * length};
                body().addBox(lamp, {0.006f, 0.016f, 0.045f}, bevel(0.004f), 1, {Finish::INDICATOR});
            }
        }
    }

    void addDoorFrame() {
        const Vec3& half = m_box.m_half;
        const float along = rear() + 0.5f * FRAME_DEPTH;
        const auto addBeam = [&](const Vec3& middle, const Vec3& size) {
            body().addBox(middle, size, bevel(0.010f), 1, {Finish::STEEL}, {}, 0.9f);
        };
        for (const float side : {-1.0f, 1.0f}) {
            addBeam(
                {side * (half.x - 0.5f * POST), m_box.m_middle.y, along}, {0.5f * POST, half.y, 0.5f * FRAME_DEPTH});
        }
        addBeam({0.0f, top() - 0.5f * HEADER, along}, {half.x - POST, 0.5f * HEADER, 0.5f * FRAME_DEPTH});
        addBeam({0.0f, floor() + 0.5f * THRESHOLD, along}, {half.x - POST, 0.5f * THRESHOLD, 0.5f * FRAME_DEPTH});
    }

    void addDoors() {
        MeshDraft left;
        const float outside = m_door.m_middle.z - m_door.m_half.z;
        left.addBox(m_door.m_middle, m_door.m_half, bevel(0.006f), 1, {Finish::CARGO});
        const Vec3 seal{m_door.m_half.x + DOOR_GAP + 0.004f, m_door.m_half.y + DOOR_GAP + 0.004f, 0.008f};
        left.addBox(m_door.m_middle, seal, 0.0f, 1, {Finish::TRIM}, {}, 0.5f);
        MeshDraft posts;
        addHinges(left, posts, outside);
        addRods(left, posts, outside);
        body().append(posts);
        body().appendMirrored(posts);
        m_draft[Part::BOOT].m_solid.append(left);
        m_draft[Part::BOOT_RIGHT].m_solid.appendMirrored(left);
    }

    /// Straps on the door that end in the pins it turns around, which are held by what is added to `posts`.
    void addHinges(MeshDraft& door, MeshDraft& posts, float outside) const {
        const bool isFine = m_detail.m_hasTrifles;
        for (std::size_t hinge = 0; hinge < HINGES; ++hinge) {
            const float share = 2.0f * (static_cast<float>(hinge) + 0.45f) / (static_cast<float>(HINGES) - 0.1f) - 1.0f;
            const Vec3 pin{m_door.m_hinge.x, m_door.m_middle.y + share * m_door.m_half.y, m_door.m_hinge.z};
            const Vec3 high{0.0f, 0.052f, 0.0f};
            door.addTube(std::array{pin - high, pin + high}, 0.0115f, isFine ? 8 : 5, {Finish::STEEL});
            door.addBox(
                {pin.x - 0.085f, pin.y, outside - 0.005f}, {0.085f, 0.024f, 0.006f}, bevel(0.004f), 1, {Finish::STEEL});
            posts.addBox({pin.x + 0.030f, pin.y, rear() - 0.006f}, {0.028f, 0.036f, 0.007f}, 0.0f, 1, {Finish::STEEL});
        }
    }

    /// The rods that lock the door above and below it, with their levers, and the catches on the frame.
    void addRods(MeshDraft& door, MeshDraft& posts, float outside) const {
        const bool isFine = m_detail.m_hasTrifles;
        const Dress steel{Finish::STEEL};
        const float behind = outside - ROD_BEHIND;
        const float foot = floor() + 0.45f * THRESHOLD;
        const float head = top() - 0.45f * HEADER;
        const float width = 2.0f * m_door.m_half.x;
        for (std::size_t rod = 0; rod < RODS.size(); ++rod) {
            const float across = DOOR_GAP + RODS[rod] * width;
            door.addTube(
                std::array{Vec3{across, foot, behind}, Vec3{across, head, behind}}, ROD_RADIUS, isFine ? 8 : 5, steel);
            for (const float end : {foot, head}) {
                door.addBox({across, end, behind + 0.006f}, {0.024f, 0.013f, 0.017f}, bevel(0.005f), 1, steel);
                posts.addBox({across, end, rear() - 0.008f}, {0.038f, 0.024f, 0.009f}, 0.0f, 1, steel, {}, 0.7f);
            }
            const float lever = m_door.m_middle.y + (2.0f * LEVER_AT[rod] - 1.0f) * m_door.m_half.y;
            const float way = rod == 0 ? 1.0f : -1.0f;
            const Vec3 grip{across + way * LEVER, lever, behind - 0.004f};
            door.addBox(grip, {LEVER, 0.014f, 0.005f}, bevel(0.004f), 1, steel);
            door.addBox(
                grip + Vec3{way * 0.8f * LEVER, 0.0f, 0.014f}, {0.024f, 0.038f, 0.014f}, bevel(0.006f), 1, steel);
            if (!isFine) {
                continue;
            }
            for (const float up : {-0.90f, -0.12f, 0.45f, 0.90f}) {
                const Vec3 guide{across, m_door.m_middle.y + up * m_door.m_half.y, 0.5f * (outside + behind)};
                door.addBox(guide, {0.026f, 0.030f, 0.5f * ROD_BEHIND + 0.002f}, bevel(0.006f), 1, steel);
            }
        }
    }

    void addClosedBox() {
        if (m_detail.m_isFar) {
            body().addBox(m_box.m_middle, m_box.m_half, 0.0f, 1, {Finish::CARGO});
            return;
        }
        const Vec3 half = m_box.m_half - Vec3{0.0f, 0.0f, 0.5f * FRAME_DEPTH};
        body().addBox(m_box.m_middle + Vec3{0.0f, 0.0f, 0.5f * FRAME_DEPTH}, half, 0.03f, 1, {Finish::CARGO});
        addDoorFrame();
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 middle = m_door.m_middle * Vec3{side, 1.0f, 1.0f};
            body().addBox(middle, m_door.m_half, 0.0f, 1, {Finish::CARGO});
        }
    }

    /// The beams below the box and the axle.
    void addCarrier() {
        const float start = m_frame.m_hullTail + 0.35f;
        const float end = m_frame.m_tail + 0.06f;
        for (const float side : {-1.0f, 1.0f}) {
            body().addBox(
                {side * 0.40f, floor() - 0.13f, 0.5f * (start + end)},
                {0.035f, 0.10f, 0.5f * (start - end)},
                0.006f,
                1,
                {Finish::STEEL},
                {},
                0.6f);
        }
        const Axle& axle = m_frame.lastAxle();
        const std::array beam{
            Vec3{-axle.m_across, m_frame.frontAxle().m_wheelRadius, axle.m_along},
            Vec3{axle.m_across, m_frame.frontAxle().m_wheelRadius, axle.m_along}};
        body().addTube(beam, 0.075f, 10, {Finish::UNDERBODY}, 0.6f);
    }

    /// The tank and the battery box between the axles, and the guards over the wheels.
    void addRunningGear() {
        const Axle& axle = m_frame.lastAxle();
        const float span = m_frame.frontAxle().m_tyreWidth + 0.03f;
        const float tank = 0.5f * (m_frame.m_hullTail - 0.35f + axle.m_along + m_frame.m_archRadius + 0.15f);
        for (const float side : {-1.0f, 1.0f}) {
            body().addBox(
                {side * 0.74f, floor() - 0.22f, tank},
                {0.22f, 0.19f, 0.42f},
                0.05f,
                2,
                {side > 0.0f ? Finish::STEEL : Finish::TRIM},
                {},
                0.8f);
            const auto guard = [&](float angle, float across) {
                const Vec3 out{0.0f, std::sin(angle), std::cos(angle)};
                const Vec3 middle{
                    side * (axle.m_across + across * span), m_frame.frontAxle().m_wheelRadius, axle.m_along};
                return SheetPoint{middle + out * (m_frame.frontAxle().m_wheelRadius + 0.055f), out, {}, 0.7f};
            };
            body().add(Sheet{evenly(0.35f, 0.5f * TURN - 0.1f, 12), std::array{-1.0f, 1.0f}, guard}, {Finish::TRIM});
        }
    }

    const VehicleFrame& m_frame;
    ShapeDetail m_detail{};
    ShapeDraft& m_draft;
    CargoBox m_box{};
    CargoDoor m_door{};
};

}  // namespace

CargoBox cargoBoxOf(const VehicleFrame& frame) noexcept {
    const float floor = 2.0f * frame.frontAxle().m_wheelRadius + BOX_FLOOR;
    const float top = frame.m_roofHeight + BOX_ABOVE_CAB;
    const float front = frame.m_hullTail - BOX_GAP;
    return {
        {0.0f, 0.5f * (floor + top), 0.5f * (front + frame.m_tail)},
        {frame.m_halfWidth + 0.05f, 0.5f * (top - floor), 0.5f * (front - frame.m_tail)}};
}

CargoDoor cargoDoorOf(const VehicleFrame& frame) noexcept {
    const CargoBox box = cargoBoxOf(frame);
    const float opening = box.m_half.x - POST;
    const float low = box.m_middle.y - box.m_half.y + THRESHOLD + DOOR_GAP;
    const float high = box.m_middle.y + box.m_half.y - HEADER - DOOR_GAP;
    const float outside = box.m_middle.z - box.m_half.z - DOOR_PROUD;
    const float middle = 0.5f * (low + high);
    return {
        .m_middle = {0.5f * opening, middle, outside + 0.5f * DOOR_THICK},
        .m_half = {0.5f * opening - DOOR_GAP, 0.5f * (high - low), 0.5f * DOOR_THICK},
        .m_hinge = {opening + HINGE_BESIDE, middle, outside - HINGE_BEHIND}};
}

void addCargoBody(const VehicleFrame& frame, const ShapeDetail& detail, ShapeDraft& draft) {
    CargoBuilder(frame, detail, draft).build();
}

}  // namespace MakersDozen::Vehicles
