/// \file
/// A human eye drawn in one layer: the view is bent through the clear cornea onto an iris drawn from noise, around a
/// white with a faint blush and veins, wet all over, and shaded by the lids it sits behind.

#include "CreatorLighting.slang"
#include "Junk/Render/Skinning.slang"

struct EyeMaterial {
    /// rgb: the iris's colour. a: the pupil's radius as a share of the iris's.
    float4 iris;
    /// x: how high the upper lid's edge is, as an angle about the eye's centre. y: the lower lid's. z: how much older
    /// the white looks, from 0 to 1. w: a number that differs between eyes.
    float4 lids;
};

[[vk::binding(0, 2)]]
ConstantBuffer<EyeMaterial> material;

struct EyeVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
    /// The position from the eye's centre in units of its radius, the eye looking along +Z.
    [[vk::location(JUNK_LOCATION_CUSTOM0)]] float4 local;
    [[vk::location(JUNK_LOCATION_JOINTS0)]] uint4 joints0;
    [[vk::location(JUNK_LOCATION_WEIGHTS0)]] float4 weights0;
};

struct EyeVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] float3 worldNormal;
    [[vk::location(2)]] float3 local;
    /// The directions to the viewer and to the first light in the eye's own space.
    [[vk::location(3)]] float3 localView;
    [[vk::location(4)]] float3 localLight;
    /// How high the point is in the head's space, as an angle about the eye's centre.
    [[vk::location(5)]] float2 facing;
};

[shader("vertex")]
EyeVaryings vertexMain(EyeVertex input) {
    EyeVaryings output;
    const float4x4 eye = junkSkinMatrix(input.joints0, float4(1.0, 0.0, 0.0, 0.0));
    const float4x4 head = junkSkinMatrix(input.joints0.yyyy, float4(1.0, 0.0, 0.0, 0.0));
    output.worldPosition = junkSkinnedWorldPosition(input.position, eye);
    output.worldNormal = junkSkinnedWorldNormal(input.normal, eye);
    output.position = junkClipPosition(output.worldPosition);
    output.local = input.local.xyz;
    const float3x3 turn = float3x3(eye[0].xyz, eye[1].xyz, eye[2].xyz);
    output.localView = mul(junkFrame.cameraPosition.xyz - output.worldPosition, turn);
    output.localLight = mul(-junkFrame.lights[0].directionType.xyz, turn);
    const float3 inHead = mul(mul(turn, input.local.xyz), float3x3(head[0].xyz, head[1].xyz, head[2].xyz));
    output.facing = float2(atan2(inHead.y, max(inHead.z, 0.05)), atan2(inHead.x, max(inHead.z, 0.05)));
    return output;
}

static const float IRIS_RADIUS = 0.485;
static const float IRIS_DEPTH = 0.80;
static const float WATER = 1.0 / 1.336;

/// The iris's colour at `at`, in units of its radius.
float3 irisColour(float2 at, float seed) {
    const float radius = length(at);
    const float angle = atan2(at.y, at.x) / (2.0 * JUNK_PI) + 0.5;
    const float pupil = material.iris.a;
    const float outwards = saturate((radius - pupil) / (1.0 - pupil));
    const float bend = (creatorNoise(float2(angle * 14.0, outwards * 2.0 + seed), 14.0) - 0.5) * 0.035;
    const float fine = creatorNoise(float2((angle + bend) * 130.0, outwards * 3.0 + seed), 130.0);
    const float coarse = creatorNoise(float2((angle + bend) * 46.0, outwards * 2.2 + seed * 3.0), 46.0);
    const float broad = creatorNoise(float2(angle * 9.0, outwards * 1.6 + seed * 7.0), 9.0);
    const float fibres = fine * 0.45 + coarse * 0.40 + broad * 0.15;
    const float collar = exp(-pow((outwards - 0.24 - (broad - 0.5) * 0.12) / 0.10, 2.0));
    const float3 base = material.iris.rgb;
    float3 colour = base * (0.42 + 1.35 * fibres * fibres * 1.6);
    colour = lerp(colour, base * float3(1.55, 1.12, 0.62) * (0.5 + fibres), collar * 0.55);
    colour *= lerp(1.0, 0.16, smoothstep(0.66, 0.98, radius));
    colour *= smoothstep(0.0, 0.10, outwards) * 0.8 + 0.2;
    return lerp(float3(0.004), colour, smoothstep(pupil - 0.035, pupil + 0.035, radius));
}

[shader("fragment")]
float4 fragmentMain(EyeVaryings input) : SV_Target0 {
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const float3 normal = normalize(input.worldNormal);
    const float normalDotView = max(dot(normal, toView), 1.0e-3);
    const float3 local = input.local;
    const float3 localView = normalize(input.localView);
    const float across = length(local.xy);

    const float3 localNormal = normalize(float3(local.xy, local.z * 0.75 + 0.02));
    const float3 bent = refract(-localView, localNormal, WATER);
    const float depth = max(local.z - IRIS_DEPTH, 0.0) / max(-bent.z, 0.2);
    const float2 at = (local.xy + bent.xy * depth) / IRIS_RADIUS;
    const float seed = material.lids.w;
    float3 iris = irisColour(at, seed);
    const float3 light = normalize(input.localLight);
    const float caustic = saturate(dot(normalize(float3(at, 0.65)), normalize(float3(-light.xy, 0.9))));
    iris *= 0.75 + 1.1 * caustic * caustic * caustic;

    const float angle = atan2(local.y, local.x);
    const float corner = saturate((abs(input.facing.y) - 0.30) * 1.6);
    const float veinNoise = creatorNoise(float2(angle * 9.0 + 40.0 + creatorNoise(local.xy * 14.0 + 9.0, 512.0) * 1.8,
                                                across * 5.0 + seed), 512.0);
    const float veins = smoothstep(0.045, 0.0, abs(veinNoise - 0.5)) * smoothstep(0.56, 0.95, across);
    float3 white = lerp(float3(0.72, 0.69, 0.655), float3(0.68, 0.52, 0.46), corner * 0.75);
    white = lerp(white, white * float3(1.0, 0.88, 0.66), material.lids.z * 0.7);
    white = lerp(white, float3(0.62, 0.20, 0.16), veins * (0.10 + 0.16 * corner + 0.10 * material.lids.z));

    const float limbus = smoothstep(IRIS_RADIUS * 0.90, IRIS_RADIUS * 1.12, across);
    float3 albedo = lerp(iris, white, limbus);

    const float upper = material.lids.x * cos(input.facing.y * 0.9) - input.facing.x;
    const float lower = input.facing.x - material.lids.y * cos(input.facing.y * 0.9);
    const float occlusion = (0.30 + 0.70 * smoothstep(-0.02, 0.30, upper)) * (0.55 + 0.45 * smoothstep(-0.02, 0.16, lower)) *
                            (1.0 - 0.45 * saturate(abs(input.facing.y) - 0.45));

    const float3 inward = normalize(lerp(normal, normalize(normal + toView), 0.35));
    float3 diffuse = float3(0.0);
    float3 highlights = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight source = junkFrame.lights[index];
        float3 toLight;
        const float3 incident = junkIncidentLight(source, input.worldPosition, toLight);
        const float shadow = lerp(creatorShadow(source, input.worldPosition, normal), 1.0, 0.15) * occlusion;
        diffuse += incident * (saturate(dot(inward, toLight) * 0.85 + 0.15) * shadow);
        const float normalDotLight = dot(normal, toLight);
        if (normalDotLight > 0.0) {
            const float3 halfway = normalize(toLight + toView);
            const float shine =
                creatorHighlight(0.11, normalDotLight, normalDotView, saturate(dot(normal, halfway)));
            highlights += incident * (min(shine, 60.0) * creatorFresnel(0.03, dot(toView, halfway)) *
                                      normalDotLight * shadow);
        }
    }
    const float3 surroundings = junkAmbientLight(normal) * occlusion;
    const float3 mirror = reflect(-toView, normal);
    const float shaded = smoothstep(0.02, 0.22, upper + mirror.y * -0.25);
    const float3 mirrored = junkReflectedRadiance(mirror, 0.04) * creatorFresnel(0.03, normalDotView) *
                            lerp(occlusion * 0.35, 1.0, shaded);
    return junkOutputColor(albedo * (diffuse / JUNK_PI + surroundings) + highlights + mirrored, 0.0);
}
