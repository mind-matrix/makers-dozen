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

/// How far the edge from `start` to `end`, both seen from a place on the floor, goes around that place, weighted by the
/// cosine to straight up. The angle between them over its sine is a fit that is within 0.001 of it.
float edgeAround(float3 start, float3 end) {
    const float3 from = normalize(start);
    const float3 to = normalize(end);
    const float cosine = dot(from, to);
    const float size = abs(cosine);
    const float fit = (0.8543985 + (0.4965155 + 0.0145206 * size) * size) / (3.4175940 + (4.1616724 + size) * size);
    const float ratio = cosine > 0.0 ? fit : 0.5 / sqrt(max(1.0 - cosine * cosine, 1.0e-7)) - fit;
    return (from.z * to.x - from.x * to.z) * ratio;
}

/// The share of the light from the whole sky that the boxes standing on the floor leave at `position`, which is as
/// `junkDynamicOcclusion` has it for a floor and for boxes that stand upright. Seen from the floor, a box has the
/// upper edges of the sides that face the place and the lower ones of the others for its outline, and what is upright
/// in between adds nothing.
float openAmongBoxes(float3 position) {
    float open = 1.0;
    const uint count = min(junkFrame.occluderCount, JUNK_MAX_OCCLUDERS);
    for (uint index = 0; index < count; ++index) {
        const JunkOccluder box = junkFrame.occluders[index];
        const float fade = junkOccluderFade(box, position);
        if (fade > 0.0) {
            const float3 middle = box.centerRange.xyz - position;
            const float2 side = box.axis0Radius.xz;
            const float2 ahead = box.axis2Softness.xz;
            const float tall = abs(box.axis0Radius.y) + abs(box.axis1Strength.y) + abs(box.axis2Softness.y);
            const float low = max(middle.y - tall, 0.0);
            const float high = max(middle.y + tall, 0.0);
            const float2 leftFront = middle.xz + side + ahead;
            const float2 rightFront = middle.xz - side + ahead;
            const float2 rightBack = middle.xz - side - ahead;
            const float2 leftBack = middle.xz + side - ahead;
            const float across = dot(middle.xz, side) / dot(side, side);
            const float along = dot(middle.xz, ahead) / dot(ahead, ahead);
            const float front = along < -1.0 ? high : low;
            const float back = along > 1.0 ? high : low;
            const float left = across < -1.0 ? high : low;
            const float right = across > 1.0 ? high : low;
            const float around =
                edgeAround(float3(leftFront.x, front, leftFront.y), float3(rightFront.x, front, rightFront.y)) +
                edgeAround(float3(rightFront.x, right, rightFront.y), float3(rightBack.x, right, rightBack.y)) +
                edgeAround(float3(rightBack.x, back, rightBack.y), float3(leftBack.x, back, leftBack.y)) +
                edgeAround(float3(leftBack.x, left, leftBack.y), float3(leftFront.x, left, leftFront.y));
            open *= 1.0 - box.axis1Strength.w * fade * saturate(abs(around));
        }
    }
    return open;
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
    if (line * dash <= 0.0) {
        return 0.0;
    }
    const float worn = smoothstep(0.25, 0.55, floorNoise(at * 14.0) * 0.6 + floorNoise(at * 51.0) * 0.4);
    return line * dash * worn;
}

[shader("fragment")]
float4 fragmentMain(ShowroomVaryings input) : SV_Target0 {
    const float3 along = normalize(input.worldPosition - junkFrame.cameraPosition.xyz);
    const float grain = (floorHash(input.position.xy) - 0.5) * 0.008;
    const float3 level = float3(along.x, max(along.y, HORIZON), along.z);
    const float2 at = input.worldPosition.xz;
    const float fineness = saturate(1.4 - 60.0 * length(fwidth(at)));
    const float around =
        input.isFloor > 0.5 ? smoothstep(0.25, 1.0, length(input.fromMiddle) / material.nature.z) : 1.0;
    float3 colour = float3(0.0);
    if (around > 0.0) {
        colour = junkReflectedRadiance(normalize(level), BACKDROP_BLUR);
    }
    if (around < 1.0) {
        const float coarse = floorNoise(at * 0.45) * 0.5 + floorNoise(at * 1.7) * 0.3 + floorNoise(at * 6.0) * 0.2;
        float fine = 0.5;
        if (fineness > 0.0) {
            fine = lerp(0.5, floorNoise(at * 95.0) * 0.6 + floorNoise(at * 41.0) * 0.4, fineness);
        }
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
        const float open = openAmongBoxes(input.worldPosition);
        const float3 diffuse = albedo * (light + junkAmbientLight(normal) * open);
        const float normalDotView = max(dot(normal, -along), 1.0e-3);
        const float3 way = reflect(along, normal);
        const float hidden = mirroredBoxes(input.worldPosition, way, roughness);
        const float3 mirrored = junkReflectedRadiance(way, roughness) *
                                junkEnvironmentBrdf(float3(0.04), roughness, normalDotView) * (1.0 - 0.80 * hidden);
        colour = lerp(diffuse + mirrored, colour, around);
    }
    return junkOutputColor(max(colour * (1.0 + grain), float3(0.0)), 1.0);
}
