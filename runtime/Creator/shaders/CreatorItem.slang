/// \file
/// Things that characters hold and wear, as `creator_kit.py item` makes them: colours, relief and finish from pictures.

#include "CreatorLighting.slang"

struct ItemMaterial {
    /// rgb: what the colours are multiplied by.
    float4 tint;
};

[[vk::binding(0, 2)]]
ConstantBuffer<ItemMaterial> material;
[[vk::binding(1, 2)]]
Texture2D albedoTexture;
/// Red and green are the direction of the surface, blue is how rough and alpha how metallic it is.
[[vk::binding(2, 2)]]
Texture2D detailTexture;
[[vk::binding(3, 2)]]
SamplerState itemSampler;

struct ItemVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
    [[vk::location(JUNK_LOCATION_TANGENT)]] float4 tangent;
    [[vk::location(JUNK_LOCATION_TEXCOORD0)]] float2 texCoord0;
};

struct ItemVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] centroid float3 worldPosition;
    [[vk::location(1)]] centroid float3 worldNormal;
    [[vk::location(2)]] centroid float4 worldTangent;
    [[vk::location(3)]] float2 texCoord0;
};

[shader("vertex")]
ItemVaryings vertexMain(ItemVertex input, [[vk::location(JUNK_LOCATION_INSTANCE_MODEL0)]] JunkInstance instance) {
    ItemVaryings output;
    output.worldPosition = junkInstanceWorldPosition(instance, input.position);
    output.worldNormal = junkInstanceWorldNormal(instance, input.normal);
    output.worldTangent = float4(junkInstanceWorldTangent(instance, input.tangent.xyz), input.tangent.w);
    output.position = junkClipPosition(output.worldPosition);
    output.texCoord0 = input.texCoord0;
    return output;
}

[shader("fragment")]
float4 fragmentMain(ItemVaryings input, bool front : SV_IsFrontFace) : SV_Target0 {
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const float3 smoothNormal = normalize(input.worldNormal) * (front ? 1.0 : -1.0);
    const float3 tangent = normalize(input.worldTangent.xyz - smoothNormal * dot(smoothNormal, input.worldTangent.xyz));
    const float3 bitangent = cross(smoothNormal, tangent) * sign(input.worldTangent.w);
    const float3 painted = albedoTexture.Sample(itemSampler, input.texCoord0).rgb * material.tint.rgb;
    const float4 detail = detailTexture.Sample(itemSampler, input.texCoord0);
    const float2 slope = detail.xy * 2.0 - 1.0;
    const float upright = sqrt(saturate(1.0 - dot(slope, slope)));

    const float3 normal = normalize(tangent * slope.x + bitangent * slope.y + smoothNormal * upright);
    const float normalDotView = max(dot(normal, toView), 1.0e-3);
    const float roughness = creatorEvenRoughness(detail.z, normal);
    const float3 albedo = painted * (1.0 - detail.w);
    const float3 reflectance = lerp(float3(0.04), painted, detail.w);

    float3 diffuse = float3(0.0);
    float3 highlights = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight light = junkFrame.lights[index];
        float3 toLight;
        const float3 incident = junkIncidentLight(light, input.worldPosition, toLight) *
                                creatorShadow(light, input.worldPosition, smoothNormal);
        const float normalDotLight = dot(normal, toLight);
        if (normalDotLight > 0.0) {
            const float3 halfway = normalize(toLight + toView);
            const float shine =
                min(creatorHighlight(roughness, normalDotLight, normalDotView, saturate(dot(normal, halfway))), 60.0);
            diffuse += incident * normalDotLight;
            highlights += incident * (shine * normalDotLight) *
                          (reflectance + (1.0 - reflectance) * creatorFresnel(0.0, dot(toView, halfway)));
        }
    }
    const float3 mirrored = junkReflectedRadiance(reflect(-toView, normal), roughness) *
                            junkEnvironmentBrdf(reflectance, roughness, normalDotView);
    return junkOutputColor(albedo * (diffuse / JUNK_PI + junkAmbientLight(normal)) + highlights + mirrored, 1.0);
}
