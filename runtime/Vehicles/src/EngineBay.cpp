#include "EngineBay.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// How far below the bonnet the engine ends.
constexpr float HEADROOM = 0.07f;
constexpr float SHADE = 0.75f;

}  // namespace

void addEngineBay(const VehicleFrame& frame, const Hull& hull, const ShapeDetail& detail, ShapeDraft& draft) {
    if (!detail.m_hasInterior) {
        return;
    }
    MeshDraft& body = draft[Part::BODY].m_solid;
    const float front = hull.edge(0.0f).z - 0.10f;
    const float rear = frame.m_cowl + 0.10f;
    const float middle = 0.5f * (front + rear);
    const float half = 0.5f * (front - rear);
    const float floor = frame.m_sill + 0.05f;
    const auto under = [&](float across, float along) { return hull.cover(across, along).m_position.y - HEADROOM; };
    const float radiatorTop = under(0.0f, front);
    body.addBox(
        {0.0f, 0.5f * (floor + radiatorTop), front - 0.03f},
        {0.58f * frame.m_halfWidth, 0.5f * (radiatorTop - floor), 0.03f},
        0.01f,
        1,
        {Finish::TRIM},
        {},
        SHADE);
    const float top =
        std::min({under(0.0f, middle + 0.5f * half), under(0.0f, middle), under(0.0f, middle - 0.5f * half)});
    const float reach = 0.62f * half;
    body.addBox(
        {0.0f, 0.5f * (floor + top) - 0.04f, middle - 0.08f * half},
        {0.24f, 0.5f * (top - floor) - 0.05f, reach},
        0.03f,
        2,
        {Finish::ENGINE},
        {},
        0.6f);
    body.addBox(
        {0.0f, top - 0.035f, middle - 0.08f * half},
        {0.17f, 0.035f, 0.92f * reach},
        0.02f,
        2,
        {Finish::CALIPER},
        {},
        SHADE);
    if (!detail.m_hasTrifles) {
        return;
    }
    for (const float share : {-0.6f, -0.2f, 0.2f, 0.6f}) {
        const Vec3 port{0.17f, top - 0.06f, middle - 0.08f * half + share * reach};
        body.addTube(
            std::array{port, port + Vec3{0.09f, 0.01f, 0.0f}, port + Vec3{0.14f, -0.08f, 0.0f}},
            0.020f,
            8,
            {Finish::STEEL},
            SHADE);
    }
    const float batteryAlong = rear + 0.13f;
    const float beside = 0.50f * frame.m_halfWidth;
    body.addBox(
        {beside, under(beside, batteryAlong) - 0.12f, batteryAlong},
        {0.085f, 0.09f, 0.11f},
        0.01f,
        1,
        {Finish::TRIM},
        {},
        SHADE);
    body.addBox(
        {-beside, under(beside, batteryAlong) - 0.10f, batteryAlong + 0.04f},
        {0.075f, 0.07f, 0.09f},
        0.03f,
        2,
        {Finish::REVERSE_LAMP, 1},
        {},
        SHADE);
    const std::array intake{
        Vec3{-0.10f, top - 0.01f, middle + 0.50f * reach},
        Vec3{-0.26f, top - 0.03f, middle + 0.70f * reach},
        Vec3{-beside, top - 0.06f, middle + 0.75f * reach},
        Vec3{-beside, top - 0.07f, front - 0.08f}};
    body.addTube(intake, 0.040f, 10, {Finish::TRIM}, SHADE);
}

}  // namespace MakersDozen::Vehicles
