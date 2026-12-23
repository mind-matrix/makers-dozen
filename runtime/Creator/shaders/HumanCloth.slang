/// \file
/// Woven or knitted cloth: a painted texture that carries its own folds, a normal texture, a fine weave drawn where the
/// viewer is close, and the soft brightening of fibres at grazing angles.

#include "CreatorLighting.slang"
#include "Junk/Render/Skinning.slang"

struct ClothMaterial {
    /// rgb: what the texture is multiplied by. a: strength of the normal texture.
    float4 tint;
    /// x: roughness. y: how bright the fibres are at grazing angles. z: threads across the texture. w: how deep the
    /// weave is.
    float4 weave;
    /// x: reflectance at normal incidence.
    float4 finish;
};

[[vk::binding(0, 2)]]
ConstantBuffer<ClothMaterial> material;
[[vk::binding(1, 2)]]
Texture2D albedoTexture;
[[vk::binding(2, 2)]]
Texture2D normalTexture;
[[vk::binding(3, 2)]]
SamplerState clothSampler;

struct ClothVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
    [[vk::location(JUNK_LOCATION_TANGENT)]] float4 tangent;
    [[vk::location(JUNK_LOCATION_TEXCOORD0)]] float2 texCoord0;
    [[vk::location(JUNK_LOCATION_JOINTS0)]] uint4 joints0;
    [[vk::location(JUNK_LOCATION_WEIGHTS0)]] float4 weights0;
};

struct ClothVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] float3 worldNormal;
    [[vk::location(2)]] float4 worldTangent;
    [[vk::location(3)]] float2 texCoord0;
};

[shader("vertex")]
ClothVaryings vertexMain(ClothVertex input) {
    ClothVaryings output;
    const float4x4 skin = junkSkinMatrix(input.joints0, input.weights0);
    output.worldPosition = junkSkinnedWorldPosition(input.position, skin);
    output.worldNormal = junkSkinnedWorldNormal(input.normal, skin);
    output.worldTangent = float4(junkSkinnedWorldTangent(input.tangent.xyz, skin), input.tangent.w);
    output.position = junkClipPosition(output.worldPosition);
    output.texCoord0 = input.texCoord0;
    return output;
}

[shader("fragment")]
float4 fragmentMain(ClothVaryings input, bool front : SV_IsFrontFace) : SV_Target0 {
    const float side = front ? 1.0 : -1.0;
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const float3 smoothNormal = normalize(input.worldNormal) * side;
    const float3 tangent = normalize(input.worldTangent.xyz - smoothNormal * dot(smoothNormal, input.worldTangent.xyz));
    const float3 bitangent = cross(smoothNormal, tangent) * (input.worldTangent.w * side);
    const float2 uv = input.texCoord0;
    const float3 painted = albedoTexture.Sample(clothSampler, uv).rgb;
    float2 slope = (normalTexture.Sample(clothSampler, uv).xy * 2.0 - 1.0) * material.tint.a;

    const float2 threads = uv * material.weave.z;
    const float2 spread = max(abs(ddx(threads)), abs(ddy(threads)));
    const float close = saturate(1.0 - max(spread.x, spread.y) * 4.0) * material.weave.w;
    const float2 wave = sin(threads * (2.0 * JUNK_PI));
    const float over = wave.x * wave.y > 0.0 ? 1.0 : 0.0;
    slope += float2(cos(threads.x * 2.0 * JUNK_PI) * over, cos(threads.y * 2.0 * JUNK_PI) * (1.0 - over)) * 0.35 * close;
    const float gap = lerp(1.0, 0.74 + 0.26 * lerp(abs(wave.y), abs(wave.x), over), close);

    const float3 normal = normalize(smoothNormal + tangent * slope.x - bitangent * slope.y);
    const float normalDotView = max(dot(normal, toView), 1.0e-3);
    const float3 albedo = painted * material.tint.rgb * gap;
    const float roughness = material.weave.x;
    const float reflectance = material.finish.x;
    const float occlusion = front ? 1.0 : 0.8;

    float3 diffuse = float3(0.0);
    float3 highlights = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight light = junkFrame.lights[index];
        float3 toLight;
        const float3 incident = junkIncidentLight(light, input.worldPosition, toLight) *
                                (creatorShadow(light, input.worldPosition, smoothNormal) * occlusion);
        const float normalDotLight = dot(normal, toLight);
        diffuse += incident * saturate((normalDotLight + 0.12) / 1.12);
        if (normalDotLight > 0.0) {
            const float3 halfway = normalize(toLight + toView);
            highlights +=
                incident * (creatorHighlight(roughness, normalDotLight, normalDotView, saturate(dot(normal, halfway))) *
                            creatorFresnel(reflectance, dot(toView, halfway)) * normalDotLight);
        }
    }
    const float3 surroundings = junkAmbientLight(front ? normal : toView) * occlusion;
    const float fibres = pow(1.0 - normalDotView, 3.0) * material.weave.y;
    float3 colour = albedo * (diffuse / JUNK_PI + surroundings) + highlights;
    colour += sqrt(albedo) * (diffuse / JUNK_PI + surroundings) * fibres;
    colour += junkReflectedRadiance(reflect(-toView, normal), roughness) *
              junkEnvironmentBrdf(float3(reflectance), roughness, normalDotView) * (occlusion * 0.7);
    return junkOutputColor(colour, 1.0);
}
