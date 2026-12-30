/// \file
/// The panes of a vehicle: tinted, mirroring their surroundings, cracked where the body around them is crumpled and
/// gone where it is crushed. What has a colour of its own is a thin film instead, such as the disc that the blades of a
/// propeller blur to: it covers as much as its shade says.

#include "VehicleTable.slang"

/// How crumpled the body is where panes start to crack, and where they fall out.
static const float CRACKS_FROM = 0.10;
static const float FALLS_FROM = 0.45;
static const float3 TINT = float3(0.010, 0.016, 0.014);

[shader("fragment")]
float4 fragmentMain(VehicleVaryings input, bool front : SV_IsFrontFace) : SV_Target0 {
#if JUNK_LOD_FADE
    if (!junkLodFadeKeeps(input.position)) {
        discard;
    }
#endif
    if (input.look.x == FINISH_OWN) {
        const uint own = input.look.y;
        const float3 encoded =
            float3(float((own >> 16u) & 255u), float((own >> 8u) & 255u), float(own & 255u)) / 255.0;
        const float3 lit = junkAmbientLight(float3(0.0, 1.0, 0.0)) * (0.02 + encoded * encoded);
        return junkOutputColor(lit, input.place.z);
    }
    const float4 state = vehicleTable.Load(int3(COLUMN_STATE, int(input.look.z), 0));
    const float crumpled = input.rest.w;
    float cracks = 0.0;
    float milky = 0.0;
    if (crumpled > CRACKS_FROM) {
        const float2 at = float2(input.rest.z + input.rest.x * 0.7, input.rest.y);
        const float2 large = vehicleCells(at * 13.0);
        const float2 small = vehicleCells(at * 38.0);
        const float fineness = saturate(1.5 - 80.0 * length(fwidth(at)));
        if (small.y < saturate((crumpled - FALLS_FROM) * 5.0) || large.y < saturate((crumpled - FALLS_FROM) * 2.0)) {
            discard;
        }
        const float amount = saturate((crumpled - CRACKS_FROM) * 6.0);
        cracks = max(1.0 - smoothstep(0.0, 0.05, large.x), fineness * (1.0 - smoothstep(0.0, 0.12, small.x)));
        cracks *= amount;
        milky = (0.16 + 0.14 * (1.0 - fineness)) * amount;
    }
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const float3 normal = normalize(input.worldNormal) * (front ? 1.0 : -1.0);
    const float normalDotView = max(dot(normal, toView), 1.0e-3);
    const float mirrors = 0.04 + 0.96 * vehicleFresnel(normalDotView);
    float3 light = junkReflectedRadiance(reflect(-toView, normal), 0.05) * mirrors;
    float3 bright = junkAmbientLight(normal);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight lamp = junkFrame.lights[index];
        float3 toLight;
        const float3 incident = junkIncidentLight(lamp, input.worldPosition, toLight);
        const float normalDotLight = dot(normal, toLight);
        if (normalDotLight > 0.0) {
            const float3 halfway = normalize(toLight + toView);
            const float shine =
                min(vehicleHighlight(0.06, normalDotLight, normalDotView, saturate(dot(normal, halfway))), 300.0);
            light += incident * (shine * normalDotLight * (0.04 + 0.96 * vehicleFresnel(dot(toView, halfway))));
            bright += incident * (normalDotLight / JUNK_PI);
        }
    }
    const float dusty = state.x * 0.45 * (0.4 + 0.6 * vehicleNoise(input.rest.xyz * 5.0));
    const float white = saturate(cracks * 0.8 + milky);
    const float dark = lerp(0.30, 0.96, state.z);
    const float covered = saturate(1.0 - (1.0 - dark) * (1.0 - white) * (1.0 - dusty));
    const float3 dusted = lerp(TINT, float3(0.12, 0.09, 0.06), dusty / max(covered, 0.01));
    const float3 body = bright * lerp(dusted, float3(0.55, 0.60, 0.60), white);
    const float alpha = 1.0 - (1.0 - covered) * (1.0 - mirrors);
    return junkOutputColor((body * covered + light) / max(alpha, 0.05), alpha);
}
