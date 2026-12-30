#include "CyclePlan.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

CyclePlan cyclePlanOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    const CycleSpace space(frame);
    const auto on = [&](float x, float y, float z) { return space.onBody({x, y, z}); };
    const auto onHead = [&](float x, float y, float z) { return space.onHead({x, y, z}); };
    const bool isRound = recipe.m_headLamps == HeadLamps::ROUND || recipe.m_headLamps == HeadLamps::SQUARE;
    const Vec3& grip = frame.m_cycle.m_grip;
    const Vec3 bar = grip - Vec3{0.13f, 0.0f, 0.0f};
    CyclePlan plan;
    plan.m_silencers = recipe.m_exhaust == Exhaust::NONE ? 0 : recipe.m_exhaust == Exhaust::SINGLE ? 1 : 2;
    switch (recipe.m_body) {
        case BodyStyle::SCOOTER:
            plan.m_lampSteers = isRound;
            plan.m_headLamp = isRound ? onHead(0.0f, 1.035f, 0.345f) : on(0.09f, 0.70f, 0.52f);
            plan.m_tailLamp = on(0.0f, 0.62f, -0.90f);
            plan.m_plate = on(0.0f, 0.44f, -0.985f);
            plan.m_plateFoot = on(0.0f, 0.55f, -0.80f);
            plan.m_mirror = grip + Vec3{0.035f, 0.21f, 0.01f};
            plan.m_mirrorFoot = bar + Vec3{0.0f, 0.02f, 0.025f};
            plan.m_silencer = on(-0.135f, 0.225f, -0.42f);
            plan.m_silencerEnd = on(-0.150f, 0.300f, -0.87f);
            plan.m_silencerRadius = 0.056f;
            break;
        case BodyStyle::RACING_BIKE:
            plan.m_headLamp = on(0.10f, 0.79f, 0.72f);
            plan.m_tailLamp = on(0.0f, 0.90f, -0.88f);
            plan.m_plate = on(0.0f, 0.62f, -1.01f);
            plan.m_plateFoot = on(0.0f, 0.82f, -0.72f);
            plan.m_mirrorsSteer = false;
            plan.m_mirror = on(0.315f, 1.005f, 0.46f);
            plan.m_mirrorFoot = on(0.135f, 0.92f, 0.56f);
            plan.m_silencer = on(-0.120f, 0.285f, -0.17f);
            plan.m_silencerEnd = on(-0.205f, 0.450f, -0.60f);
            plan.m_silencerRadius = 0.054f;
            break;
        case BodyStyle::DIRT_BIKE:
            plan.m_lampSteers = true;
            plan.m_headLamp = onHead(0.0f, 1.02f, 0.53f);
            plan.m_tailLamp = on(0.0f, 0.985f, -1.00f);
            plan.m_plate = on(0.0f, 0.80f, -1.04f);
            plan.m_plateFoot = on(0.0f, 0.955f, -0.86f);
            plan.m_hasMirrors = true;
            plan.m_mirror = grip + Vec3{-0.01f, 0.17f, 0.01f};
            plan.m_mirrorFoot = bar + Vec3{0.0f, 0.015f, 0.02f};
            plan.m_silencer = on(-0.120f, 0.765f, -0.26f);
            plan.m_silencerEnd = on(-0.150f, 0.865f, -0.70f);
            plan.m_silencerRadius = 0.050f;
            break;
        case BodyStyle::QUAD_BIKE:
            plan.m_headLamp = on(0.240f, 0.590f, 1.000f);
            plan.m_tailLamp = on(0.215f, 0.585f, -0.985f);
            plan.m_plate = on(0.0f, 0.50f, -1.00f);
            plan.m_plateFoot = on(0.0f, 0.590f, -0.940f);
            plan.m_mirror = grip + Vec3{0.02f, 0.16f, 0.01f};
            plan.m_mirrorFoot = bar + Vec3{0.0f, 0.015f, 0.02f};
            plan.m_silencer = on(-0.150f, 0.500f, -0.48f);
            plan.m_silencerEnd = on(-0.150f, 0.580f, -0.93f);
            plan.m_silencerRadius = 0.058f;
            break;
        default:
            plan.m_lampSteers = true;
            plan.m_headLamp = onHead(0.0f, 0.90f, 0.385f);
            plan.m_tailLamp = frame.m_cycle.m_saddle + Vec3{0.0f, -0.13f, -0.045f};
            plan.m_hasPlate = false;
            plan.m_hasMirrors = false;
            plan.m_silencers = 0;
            break;
    }
    return plan;
}

}  // namespace MakersDozen::Vehicles
