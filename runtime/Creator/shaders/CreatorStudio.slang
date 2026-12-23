/// \file
/// The room around a character: a floor that runs into the backdrop with no seam, a pool of light behind the subject,
/// the subject's shadow, and a dark touch under its feet.

#include "CreatorLighting.slang"

struct StudioMaterial {
    /// rgb: the backdrop where the light falls. a: how wide the pool of light is, as a cosine's power.
    float4 lit;
    /// rgb: the backdrop far from the light.
    float4 unlit;
    /// rgb: the floor close to the subject. a: the distance at which the floor has become the backdrop.
    float4 ground;
    /// xz: where the feet are, left then right. y: how high they are off the ground.
    float4 leftFoot;
    float4 rightFoot;
    /// xyz: the direction from the viewer to the pool of light.
    float4 pool;
};

/// How far from the subject, in metres, its shadow has mostly dissolved, as one from a wide lamp does.
static const float SHADOW_FADES = 0.9;

[[vk::binding(0, 2)]]
ConstantBuffer<StudioMaterial> material;

struct StudioVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] float3 worldNormal;
};

struct StudioVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
};

[shader("vertex")]
StudioVaryings vertexMain(
    StudioVertex input,
    [[vk::location(JUNK_LOCATION_INSTANCE_MODEL0)]] JunkInstance instance) {
    StudioVaryings output;
    output.worldPosition = junkInstanceWorldPosition(instance, input.position);
    output.worldNormal = input.normal;
    output.position = creatorCastsShadow() ? float4(0.0, 0.0, -2.0, 1.0) : junkClipPosition(output.worldPosition);
    return output;
}

float underFoot(float3 position, float4 foot) {
    const float2 apart = position.xz - foot.xz;
    const float reach = 0.13 + max(foot.y, 0.0) * 0.8;
    return exp(-dot(apart, apart) / (reach * reach)) * (0.62 / (1.0 + max(foot.y, 0.0) * 14.0));
}

[shader("fragment")]
float4 fragmentMain(StudioVaryings input) : SV_Target0 {
    const float3 along = normalize(input.worldPosition - junkFrame.cameraPosition.xyz);
    const float3 level = normalize(float3(along.x, along.y * 0.8, along.z));
    const float pool = pow(saturate(dot(level, material.pool.xyz) * 0.5 + 0.5), material.lit.a);
    float3 colour = lerp(material.unlit.rgb, material.lit.rgb, pool);
    if (input.worldNormal.y > 0.5) {
        const float away = length(input.worldPosition.xz) / material.ground.a;
        const float share = exp(-away * away * 2.2);
        const JunkLight key = junkFrame.lights[0];
        const float reach = length(input.worldPosition.xz) / SHADOW_FADES;
        const float cast = creatorShadow(key, input.worldPosition, float3(0.0, 1.0, 0.0));
        const float shadow = lerp(1.0, cast, exp(-reach * reach));
        const float feet = (1.0 - underFoot(input.worldPosition, material.leftFoot)) *
                           (1.0 - underFoot(input.worldPosition, material.rightFoot));
        const float3 floorColour = lerp(colour, material.ground.rgb, share * 0.55);
        colour = floorColour * lerp(0.42, 1.0, shadow) * feet;
    }
    const float grain = (creatorHash(input.position.xy) - 0.5) * 0.006;
    return junkOutputColor(max(colour * (1.0 + grain * 2.0) + grain * 0.02, float3(0.0)), 0.0);
}
