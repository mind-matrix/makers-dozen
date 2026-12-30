#include "CyclePlan.h"

#include "CycleParts.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

CyclePlan cyclePlanOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    const CycleSpace space(frame);
    const auto on = [&](float x, float y, float z) { return space.onBody({x, y, z}); };
    const auto onHead = [&](float x, float y, float z) { return space.onHead({x, y, z}); };
    const bool isRound = recipe.m_headLamps == HeadLamps::ROUND || recipe.m_headLamps == HeadLamps::SQUARE;
    const Vec3& grip = frame.m_cycle.m_grip;
    const Vec3 bar = grip - gripDirection(recipe.m_handlebars) * 0.13f;
    CyclePlan plan;
    plan.m_silencers = recipe.m_exhaust == Exhaust::NONE ? 0 : recipe.m_exhaust == Exhaust::SINGLE ? 1 : 2;
    switch (recipe.m_body) {
        case BodyStyle::SCOOTER:
            plan.m_lampSteers = isRound;
            plan.m_headLamp = isRound ? onHead(0.0f, 1.035f, 0.345f) : on(0.105f, 0.715f, 0.46f);
            plan.m_tailLamp = on(0.0f, 0.664f, -0.868f);
            plan.m_plate = on(0.0f, 0.440f, -0.970f);
            plan.m_plateFoot = on(0.0f, 0.560f, -0.850f);
            plan.m_mirror = grip + Vec3{0.035f, 0.21f, 0.01f};
            plan.m_mirrorFoot = bar + Vec3{0.0f, 0.010f, 0.009f};
            plan.m_silencer = on(-0.135f, 0.225f, -0.42f);
            plan.m_silencerEnd = on(-0.150f, 0.300f, -0.87f);
            plan.m_silencerRadius = 0.056f;
            break;
        case BodyStyle::RACING_BIKE:
            plan.m_headLamp = on(0.125f, 0.80f, 0.71f);
            plan.m_tailLamp = on(0.0f, 0.98f, -0.86f);
            plan.m_plate = on(0.0f, 0.70f, -0.975f);
            plan.m_plateFoot = on(0.0f, 0.862f, -0.660f);
            plan.m_mirrorsSteer = false;
            plan.m_mirror = on(0.300f, 1.050f, 0.560f);
            plan.m_mirrorFoot = on(0.124f, 0.862f, 0.683f);
            plan.m_silencer = on(-0.150f, 0.290f, -0.235f);
            plan.m_silencerEnd = on(-0.226f, 0.425f, -0.590f);
            plan.m_silencerRadius = 0.066f;
            break;
        case BodyStyle::DIRT_BIKE:
            plan.m_lampSteers = true;
            plan.m_headLamp = onHead(0.0f, 1.02f, 0.53f);
            plan.m_tailLamp = on(0.0f, 0.984f, -1.000f);
            plan.m_plate = on(0.0f, 0.800f, -1.045f);
            plan.m_plateFoot = on(0.0f, 0.998f, -0.860f);
            plan.m_hasMirrors = true;
            plan.m_mirror = grip + Vec3{-0.01f, 0.17f, 0.01f};
            plan.m_mirrorFoot = bar + Vec3{0.0f, 0.010f, 0.009f};
            plan.m_silencer = on(-0.086f, 0.745f, -0.340f);
            plan.m_silencerEnd = on(-0.112f, 0.892f, -0.850f);
            plan.m_silencerRadius = 0.047f;
            break;
        case BodyStyle::QUAD_BIKE:
            plan.m_headLamp = on(0.152f, 0.602f, 0.944f);
            plan.m_tailLamp = on(0.050f, 0.744f, -0.992f);
            plan.m_plate = on(0.0f, 0.575f, -1.000f);
            plan.m_plateFoot = on(0.0f, 0.708f, -0.930f);
            plan.m_mirror = grip + Vec3{0.02f, 0.16f, 0.01f};
            plan.m_mirrorFoot = bar + Vec3{0.0f, 0.010f, 0.009f};
            plan.m_silencer = on(-0.168f, 0.612f, -0.480f);
            plan.m_silencerEnd = on(-0.186f, 0.690f, -0.960f);
            plan.m_silencerRadius = 0.052f;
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
