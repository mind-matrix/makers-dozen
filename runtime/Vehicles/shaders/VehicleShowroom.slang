/// \file
/// The ground a vehicle stands on and what is around it: a floor with its shadow and its blurred mirror image, which
/// turns into the light from around in the distance.

#include "Junk/Render/Material.slang"
#include "Junk/Render/DynamicOcclusion.slang"
#include "Junk/Render/ReflectionProbes.slang"
#include "Junk/Render/Shadows.slang"

struct ShowroomMaterial {
    /// rgb: the colour of the floor. w: its roughness.
    float4 floor;
    /// x: how much the floor varies. y: how wet it is. z: the distance at which it has become part of what is around.
    /// w: the `Setting`.
    float4 nature;
};

[[vk::binding(0, 2)]]
ConstantBuffer<ShowroomMaterial> material;

/// How blurred what is around is, as things far behind a vehicle are in a photograph.
static const float BACKDROP_BLUR = 0.10;
/// The lowest direction, as a sine, in which what is around shows none of the ground.
static const float HORIZON = 0.022;

struct ShowroomVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    /// 1 on the floor and 0 on the dome.
    [[vk::location(1)]] float isFloor;
    /// Where on the floor it is, from the middle of the place.
    [[vk::location(2)]] float2 fromMiddle;
};

struct ShowroomVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
};

[shader("vertex")]
ShowroomVaryings vertexMain(
    ShowroomVertex input,
    [[vk::location(JUNK_LOCATION_INSTANCE_MODEL0)]] JunkInstance instance) {
    ShowroomVaryings output;
    output.worldPosition = junkInstanceWorldPosition(instance, input.position);
    output.isFloor = input.normal.y;
    output.fromMiddle = input.position.xz;
    output.position = junkClipPosition(output.worldPosition);
    return output;
}

float floorHash(float2 at) {
    const float3 p = frac(float3(at.xyx) * 0.1031);
    const float3 q = p + dot(p, p.yzx + 33.33);
    return frac((q.x + q.y) * q.z);
}

float floorNoise(float2 at) {
    const float2 cell = floor(at);
    const float2 part = at - cell;
    const float2 blend = part * part * (3.0 - 2.0 * part);
    return lerp(
        lerp(floorHash(cell), floorHash(cell + float2(1.0, 0.0)), blend.x),
        lerp(floorHash(cell + float2(0.0, 1.0)), floorHash(cell + float2(1.0, 1.0)), blend.x),
        blend.y);
}

/// How much of what the floor mirrors towards `way` the boxes on it hide, blurred by `roughness`.
float mirroredBoxes(float3 position, float3 way, float roughness) {
    float hidden = 0.0;
    const uint count = min(junkFrame.occluderCount, JUNK_MAX_OCCLUDERS);
    for (uint index = 0; index < count; ++index) {
        const JunkOccluder box = junkFrame.occluders[index];
        const float3 axes[3] = {box.axis0Radius.xyz, box.axis1Strength.xyz, box.axis2Softness.xyz};
        const float3 from = position - box.centerRange.xyz;
        float3 start;
        float3 step;
        for (int axis = 0; axis < 3; ++axis) {
            const float squared = max(dot(axes[axis], axes[axis]), 1.0e-6);
            start[axis] = dot(from, axes[axis]) / squared;
            step[axis] = dot(way, axes[axis]) / squared;
        }
        const float3 inverse = 1.0 / (step + select(abs(step) < 1.0e-5, float3(1.0e-5), float3(0.0)));
        const float3 near = min((-1.0 - start) * inverse, (1.0 - start) * inverse);
        const float3 far = max((-1.0 - start) * inverse, (1.0 - start) * inverse);
        const float enter = max(max(near.x, near.y), max(near.z, 0.0));
        const float leave = min(min(far.x, far.y), far.z);
        const float blur = 0.10 + (0.6 + 1.6 * roughness) * roughness * (enter + 0.4);
        hidden = max(hidden, smoothstep(-blur, blur, leave - enter) * smoothstep(-0.2, 0.1, leave));
    }
    return hidden;
}

/// White lines along the road at both sides, worn thin in places.
float roadLines(float2 at) {
    const float line = 1.0 - smoothstep(0.055, 0.075, abs(abs(at.x) - 1.95));
    const float dash = smoothstep(0.02, 0.05, abs(frac(at.y / 6.0) - 0.5) - 0.18);
    const float worn = smoothstep(0.25, 0.55, floorNoise(at * 14.0) * 0.6 + floorNoise(at * 51.0) * 0.4);
    return line * dash * worn;
}

[shader("fragment")]
float4 fragmentMain(ShowroomVaryings input) : SV_Target0 {
    const float3 along = normalize(input.worldPosition - junkFrame.cameraPosition.xyz);
    const float grain = (floorHash(input.position.xy) - 0.5) * 0.008;
    const float3 level = float3(along.x, max(along.y, HORIZON), along.z);
    float3 colour = junkReflectedRadiance(normalize(level), BACKDROP_BLUR);
    if (input.isFloor > 0.5) {
        const float2 at = input.worldPosition.xz;
        const float away = length(input.fromMiddle) / material.nature.z;
        const float fineness = saturate(1.4 - 60.0 * length(fwidth(at)));
        const float coarse = floorNoise(at * 0.45) * 0.5 + floorNoise(at * 1.7) * 0.3 + floorNoise(at * 6.0) * 0.2;
        const float fine = lerp(0.5, floorNoise(at * 95.0) * 0.6 + floorNoise(at * 41.0) * 0.4, fineness);
        const float varied = 1.0 + material.nature.x * ((coarse - 0.5) * 0.7 + (fine - 0.5) * 1.1);
        float3 albedo = material.floor.rgb * varied;
        const bool isRoad = material.nature.w > 0.5;
        if (isRoad) {
            albedo = lerp(albedo, float3(0.52, 0.51, 0.48), roadLines(at) * 0.85);
        }
        const float puddle = material.nature.y * smoothstep(0.44, 0.60, coarse);
        const float damp = material.nature.y * 0.55;
        const float roughness = lerp(lerp(material.floor.w, 0.24, damp), 0.045, puddle);
        albedo *= 1.0 - 0.55 * max(damp, puddle);
        const float3 normal = float3(0.0, 1.0, 0.0);
        float3 light = float3(0.0);
        for (uint index = 0; index < junkFrame.lightCount; ++index) {
            const JunkLight lamp = junkFrame.lights[index];
            float3 toLight;
            const float3 incident = junkIncidentLight(lamp, input.worldPosition, toLight);
            const float cosine = saturate(dot(normal, toLight));
            light += incident * (cosine / JUNK_PI * junkLightShadow(lamp, input.worldPosition, normal));
        }
        const float open = junkDynamicOcclusion(input.worldPosition, normal);
        const float3 diffuse = albedo * (light + junkAmbientLight(normal) * open);
        const float normalDotView = max(dot(normal, -along), 1.0e-3);
        const float3 way = reflect(along, normal);
        const float hidden = mirroredBoxes(input.worldPosition, way, roughness);
        const float3 mirrored = junkReflectedRadiance(way, roughness) *
                                junkEnvironmentBrdf(float3(0.04), roughness, normalDotView) * (1.0 - 0.80 * hidden);
        colour = lerp(diffuse + mirrored, colour, smoothstep(0.25, 1.0, away));
    }
    return junkOutputColor(max(colour * (1.0 + grain), float3(0.0)), 1.0);
}
