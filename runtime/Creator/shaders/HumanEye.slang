/// \file
/// A human eye drawn in one layer: the view is bent through the clear cornea onto an iris drawn from noise, around a
/// white with a faint blush and veins, wet all over, and shaded by the lids it sits behind.

#include "CreatorLighting.slang"
#include "EyeSurface.slang"
#include "Junk/Render/Skinning.slang"

[[vk::binding(0, 2)]]
ConstantBuffer<EyeMaterial> material;

struct EyeVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
    /// The position from the eye's centre in units of its radius, the eye looking along +Z, and which way along the X
    /// axis the nose is.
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
    /// How high the point is in the head's space and how far towards the nose, as angles about the eye's centre.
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
    output.facing = float2(atan2(inHead.y, max(inHead.z, 0.05)), atan2(inHead.x * input.local.w, max(inHead.z, 0.05)));
    return output;
}

static const float IRIS_DEPTH = 0.80;
static const float WATER = 1.0 / 1.336;
/// How far the surface of the tears along the lower lid leans upwards.
static const float TEARS_RISE = 0.9;

[shader("fragment")]
float4 fragmentMain(EyeVaryings input) : SV_Target0 {
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const EyeShade shade = eyeShade(material, input.facing);
    const float3 normal = normalize(normalize(input.worldNormal) + float3(0.0, TEARS_RISE * shade.tears, 0.0));
    const float normalDotView = max(dot(normal, toView), 1.0e-3);
    const float3 local = input.local;
    const float3 localView = normalize(input.localView);

    const float3 localNormal = normalize(float3(local.xy, local.z * 0.75 + 0.02));
    const float3 bent = refract(-localView, localNormal, WATER);
    const float depth = max(local.z - IRIS_DEPTH, 0.0) / max(-bent.z, 0.2);
    const float2 at = (local.xy + bent.xy * depth) / IRIS_RADIUS;
    float3 iris = irisColour(material, at);
    const float3 light = normalize(input.localLight);
    const float caustic = saturate(dot(normalize(float3(at, 0.65)), normalize(float3(-light.xy, 0.9))));
    iris *= 0.75 + 1.1 * caustic * caustic * caustic;

    const float3 albedo = eyeAlbedo(material, local.xy, input.facing.y, iris);
    const float occlusion = shade.occlusion;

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
            highlights += incident * (min(shine, 90.0) * creatorFresnel(0.03, dot(toView, halfway)) *
                                      normalDotLight * shadow);
        }
    }
    const float3 surroundings = junkAmbientLight(normal) * occlusion;
    const float3 mirror = reflect(-toView, normal);
    const float shaded = smoothstep(0.02, 0.22, shade.upper + mirror.y * -0.25);
    const float3 mirrored = junkReflectedRadiance(mirror, 0.04) * creatorFresnel(0.03, normalDotView) *
                            lerp(occlusion * 0.35, 1.0, shaded);
    return junkOutputColor(albedo * (diffuse / JUNK_PI + surroundings) + highlights + mirrored, 1.0);
}
