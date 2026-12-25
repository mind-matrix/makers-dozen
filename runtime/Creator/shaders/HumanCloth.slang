/// \file
/// Woven or knitted cloth: a painted texture that carries its own folds, a normal texture, the weave of its fabric, and
/// the soft brightening of fibres at grazing angles.

#include "CreatorLighting.slang"
#include "Junk/Render/Skinning.slang"

struct ClothMaterial {
    /// x: roughness. y: how bright the fibres are at grazing angles. z: how many tiles of the weave the texture is wide.
    /// w: how deep the weave is.
    float4 weave;
    /// x: reflectance at normal incidence. y: how much of all light is kept from it, from 0 to 1. z: strength of the
    /// normal texture. w: how pale undyed threads are.
    float4 finish;
};

[[vk::binding(0, 2)]]
ConstantBuffer<ClothMaterial> material;
/// In alpha, how much of the weave shows.
[[vk::binding(1, 2)]]
Texture2D albedoTexture;
[[vk::binding(2, 2)]]
Texture2D normalTexture;
/// As `MakersDozen::Creator::weaveTile`.
[[vk::binding(5, 2)]]
Texture2D weaveTexture;
[[vk::binding(3, 2)]]
SamplerState clothSampler;
/// How the cloth swings: a column per node, how far it is from where the body carries it, and how it has turned; then
/// the hip and the knee of either thigh, each with the thigh's radius there, and the same as they are at rest.
[[vk::binding(4, 2)]]
Texture2D swayTexture;

/// How steep the weave is where it is deepest.
static const float WEAVE_SLOPE = 1.6;
static const float3 UNDYED = float3(0.62, 0.64, 0.66);
static const float PRINT_ROUGHNESS = 0.6;
/// The same as `ClothLayers::NEAR`, in metres.
static const float NEAR = 0.032;

struct ClothVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
    [[vk::location(JUNK_LOCATION_TANGENT)]] float4 tangent;
    [[vk::location(JUNK_LOCATION_TEXCOORD0)]] float2 texCoord0;
    /// The joints that move the skin under the cloth and their weights, as `junkSkinMatrixOfPairs` reads them, and in
    /// xyz the direction away from that skin.
    [[vk::location(JUNK_LOCATION_CUSTOM0)]] uint4 skinJoints;
    [[vk::location(JUNK_LOCATION_CUSTOM1)]] uint4 skinWeights;
    [[vk::location(JUNK_LOCATION_CUSTOM2)]] float4 away;
    /// The nodes the cloth swings with, and their weights.
    [[vk::location(JUNK_LOCATION_CUSTOM3)]] uint4 nodes;
    [[vk::location(JUNK_LOCATION_CUSTOM4)]] float4 nodeWeights;
    /// x: how far the cloth may come closer to what it lies on, over `NEAR`. y: how deep it lies under other clothes,
    /// from 0 to 1. z: 1 on sleeves, which the thighs do not push aside.
    [[vk::location(JUNK_LOCATION_CUSTOM5)]] float4 fit;
    /// The joints that move the cloth itself and their weights.
    [[vk::location(JUNK_LOCATION_CUSTOM6)]] uint4 joints;
    [[vk::location(JUNK_LOCATION_CUSTOM7)]] uint4 weights;
};

struct ClothVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] float3 worldNormal;
    [[vk::location(2)]] float4 worldTangent;
    [[vk::location(3)]] float2 texCoord0;
};

/// How little of a direction may lead away from a thigh before the shortest way out is taken instead.
static const float LEAST_AWAY = 0.35;
/// How much a thigh must point towards cloth to push all of it aside.
static const float FULLY_TOWARDS = 0.25;
/// How much more a thigh must point towards cloth than at rest for the cloth to lie on it rather than as deep in it as
/// at rest.
static const float FULLY_RAISED = 0.45;

/// The way from the hip of the thigh in the columns `column` and `column + 1` to its knee.
float3 alongThigh(int column) {
    return normalize(swayTexture.Load(int3(column + 1, 2, 0)).xyz - swayTexture.Load(int3(column, 2, 0)).xyz);
}

/// From the middle line of a thigh to `position`, then how thick the thigh is there. The thigh is in the columns
/// `column`, its hip, and `column + 1`, its knee.
float4 aroundThigh(int column, float3 position) {
    const float4 hip = swayTexture.Load(int3(column, 2, 0));
    const float4 knee = swayTexture.Load(int3(column + 1, 2, 0));
    const float3 along = knee.xyz - hip.xyz;
    const float share = saturate(dot(position - hip.xyz, along) / max(dot(along, along), 1.0e-6));
    return float4(position - hip.xyz - along * share, lerp(hip.w, knee.w, share));
}

/// What to add to a point of cloth on the side `aside` of the body for it to be no deeper than `depth` inside of a
/// thigh, as `wayOut` does.
float3 wayOutOfThigh(int column, float3 position, float3 aside, float depth) {
    const float4 around = aroundThigh(column, position);
    const float radius = max(around.w - depth, 0.0);
    const float inside = radius * radius - dot(around.xyz, around.xyz);
    if (inside <= 0.0) {
        return float3(0.0);
    }
    const float3 along = alongThigh(column);
    const float3 away = aside - along * dot(aside, along);
    const float3 direction = normalize(length(away) < LEAST_AWAY ? around.xyz : away);
    const float towards = dot(around.xyz, direction);
    return direction * ((sqrt(towards * towards + inside) - towards) * saturate(dot(along, aside) / FULLY_TOWARDS));
}

[shader("vertex")]
ClothVaryings vertexMain(ClothVertex input) {
    ClothVaryings output;
    const float4x4 cloth = junkSkinMatrixOfPairs(input.joints, input.weights);
    const float4x4 skin = junkSkinMatrixOfPairs(input.skinJoints, input.skinWeights);
    float3 swung = float3(0.0);
    float3 leant = float3(0.0);
    for (uint slot = 0; slot < 4; ++slot) {
        swung += swayTexture.Load(int3(int(input.nodes[slot]), 0, 0)).xyz * input.nodeWeights[slot];
        leant += swayTexture.Load(int3(int(input.nodes[slot]), 1, 0)).xyz * input.nodeWeights[slot];
    }
    const float3 outward = normalize(junkSkinnedWorldNormal(input.normal, cloth));
    const float3 away = normalize(junkSkinnedWorldNormal(input.away.xyz, skin));
    const float3 held = junkSkinnedWorldPosition(input.position, skin);
    output.worldPosition = junkSkinnedWorldPosition(input.position, cloth) + swung;
    output.worldPosition += away * max(-input.fit.x * NEAR - dot(output.worldPosition - held, away), 0.0);
    const float3 aside = normalize(junkSkinnedWorldNormal(float3(input.position.x, 0.0, input.position.z), cloth));
    for (int column = input.fit.z > 0.5 ? 4 : 0; column < 4; column += 2) {
        const float4 resting = aroundThigh(column + 4, input.position);
        const float towards = dot(alongThigh(column + 4), normalize(float3(input.position.x, 0.0, input.position.z)));
        const float raised = saturate((dot(alongThigh(column), aside) - towards) / FULLY_RAISED);
        const float depth = max(resting.w - length(resting.xyz), 0.0) * (1.0 - raised);
        output.worldPosition += wayOutOfThigh(column, output.worldPosition, aside, depth);
    }
    output.worldNormal = outward + leant;
    output.worldTangent = float4(junkSkinnedWorldTangent(input.tangent.xyz, cloth), input.tangent.w);
    output.position = creatorPositionBehind(output.worldPosition, input.fit.y);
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
    const float4 painted = albedoTexture.Sample(clothSampler, uv);
    const float4 threads = weaveTexture.Sample(clothSampler, uv * material.weave.z);
    const float depth = material.weave.w * painted.a;
    const float2 slope = (normalTexture.Sample(clothSampler, uv).xy * 2.0 - 1.0) * material.finish.z +
                         (threads.xy * 2.0 - 1.0) * (WEAVE_SLOPE * depth);

    const float3 normal = normalize(smoothNormal + tangent * slope.x - bitangent * slope.y);
    const float normalDotView = max(dot(normal, toView), 1.0e-3);
    const float3 albedo = lerp(painted.rgb, UNDYED, (1.0 - threads.a) * material.finish.w * painted.a) *
                          lerp(1.0, threads.b, depth);
    const float roughness =
        creatorEvenRoughness(lerp(min(material.weave.x, PRINT_ROUGHNESS), material.weave.x, painted.a), normal);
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
    const float fibres = pow(1.0 - normalDotView, 3.0) * material.weave.y * painted.a;
    float3 colour = albedo * (diffuse / JUNK_PI + surroundings) + highlights;
    colour += sqrt(albedo) * (diffuse / JUNK_PI + surroundings) * fibres;
    colour += junkReflectedRadiance(reflect(-toView, normal), roughness) *
              junkEnvironmentBrdf(float3(reflectance), roughness, normalDotView) * (occlusion * 0.7);
    return junkOutputColor(colour * (1.0 - material.finish.y), 0.0);
}
