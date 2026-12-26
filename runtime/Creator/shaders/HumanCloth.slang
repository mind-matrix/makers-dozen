/// \file
/// Woven or knitted cloth: a painted texture that carries its own folds, a normal texture, the weave of its fabric, and
/// the soft brightening of fibres at grazing angles.

#include "ClothSurface.slang"
#include "CreatorLighting.slang"
#include "Junk/Render/Skinning.slang"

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
/// the hip and the knee of either thigh at rest, each with the thigh's radius there, and the joints that move these;
/// after the joint of a hip, how much that thigh takes the cloth along.
[[vk::binding(4, 2)]]
Texture2D swayTexture;

/// The same as `ClothLayers::NEAR`, in metres.
static const float NEAR = 0.032;
/// Further than cloth gets out from where it lies, in metres.
static const float FURTHEST = 1.0;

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
    /// from 0 to 1. z: 1 on sleeves, which the thighs do not push aside. w: 1 where other cloth keeps it from getting
    /// further out than it lies.
    [[vk::location(JUNK_LOCATION_CUSTOM5)]] float4 fit;
    /// The joints that move the cloth itself and their weights.
    [[vk::location(JUNK_LOCATION_CUSTOM6)]] uint4 joints;
    [[vk::location(JUNK_LOCATION_CUSTOM7)]] uint4 weights;
};

/// What the light depends on is taken from where the triangle covers the pixel, so that the edge of a sliver is not lit
/// as if it reached the middle of the pixel. What is compared between pixels is not.
struct ClothVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] centroid float3 worldPosition;
    [[vk::location(1)]] centroid float3 worldNormal;
    [[vk::location(2)]] centroid float4 worldTangent;
    [[vk::location(3)]] float2 texCoord0;
};

/// How little of a direction may lead away from a thigh before the shortest way out is taken instead.
static const float LEAST_AWAY = 0.35;
/// How much a thigh must point towards cloth to push all of it aside.
static const float FULLY_TOWARDS = 0.25;
/// How much more a thigh must point towards cloth than at rest for the cloth to lie on it rather than as deep in it as
/// at rest.
static const float FULLY_RAISED = 0.45;

/// From how far above the hips a thigh takes the cloth along, over how far that comes on, and how far from the middle of
/// the body one thigh alone does, in metres.
static const float TAKEN_BELOW = 0.26;
static const float TAKEN_OVER = 0.16;
static const float TAKEN_BESIDE = 0.05;

/// The middle line of a thigh and how thick it is at either end.
struct Thigh {
    float4 hip;
    float4 knee;
};

/// The thigh on the side `side`, 0 or 1, at rest.
Thigh restingThigh(int side) {
    Thigh thigh;
    thigh.hip = swayTexture.Load(int3(side * 2, 2, 0));
    thigh.knee = swayTexture.Load(int3(side * 2 + 1, 2, 0));
    return thigh;
}

/// Where the end `resting` of a thigh is in the world, which the joint in the column `column` moves.
float4 movedEnd(float4 resting, int column) {
    const uint joint = uint(swayTexture.Load(int3(column, 2, 0)).x + 0.5);
    return float4(mul(junkJoints[JUNK_FIRST_JOINT + joint].transform, float4(resting.xyz, 1.0)).xyz, resting.w);
}

/// The way from the hip of `thigh` to its knee.
float3 alongThigh(Thigh thigh) {
    return normalize(thigh.knee.xyz - thigh.hip.xyz);
}

/// How much of the way the thighs bring cloth at `position` at rest from hanging to moving with the skin under it.
float takenAlong(float3 position) {
    const float left = swayTexture.Load(int3(4, 2, 0)).y;
    const float right = swayTexture.Load(int3(6, 2, 0)).y;
    const float low = saturate((restingThigh(0).hip.y + TAKEN_BELOW - position.y) / TAKEN_OVER);
    return lerp(right, left, smoothstep(-TAKEN_BESIDE, TAKEN_BESIDE, position.x)) * low;
}

/// From the middle line of `thigh` to `position`, then how thick the thigh is there.
float4 aroundThigh(Thigh thigh, float3 position) {
    const float3 along = thigh.knee.xyz - thigh.hip.xyz;
    const float share = saturate(dot(position - thigh.hip.xyz, along) / max(dot(along, along), 1.0e-6));
    return float4(position - thigh.hip.xyz - along * share, lerp(thigh.hip.w, thigh.knee.w, share));
}

/// What to add to a point of cloth on the side `aside` of the body for it to be no deeper than `depth` inside of
/// `thigh`, as `wayOut` does.
float3 wayOutOfThigh(Thigh thigh, float3 position, float3 aside, float depth) {
    const float4 around = aroundThigh(thigh, position);
    const float radius = max(around.w - depth, 0.0);
    const float inside = radius * radius - dot(around.xyz, around.xyz);
    if (inside <= 0.0) {
        return float3(0.0);
    }
    const float3 along = alongThigh(thigh);
    const float3 away = aside - along * dot(aside, along);
    const float3 direction = normalize(length(away) < LEAST_AWAY ? around.xyz : away);
    const float towards = dot(around.xyz, direction);
    return direction * ((sqrt(towards * towards + inside) - towards) * saturate(dot(along, aside) / FULLY_TOWARDS));
}

[shader("vertex")]
ClothVaryings vertexMain(ClothVertex input) {
    ClothVaryings output;
    const bool isSleeve = input.fit.z > 0.5;
    const float taken = isSleeve ? 0.0 : takenAlong(input.position);
    const float4x4 skin = junkSkinMatrixOfPairs(input.skinJoints, input.skinWeights);
    const float4x4 cloth = junkSkinMatrixOfPairs(input.joints, input.weights) * (1.0 - taken) + skin * taken;
    float3 swung = float3(0.0);
    float3 leant = float3(0.0);
    for (uint slot = 0; slot < 4; ++slot) {
        swung += swayTexture.Load(int3(int(input.nodes[slot]), 0, 0)).xyz * input.nodeWeights[slot];
        leant += swayTexture.Load(int3(int(input.nodes[slot]), 1, 0)).xyz * input.nodeWeights[slot];
    }
    const float3 outward = normalize(junkSkinnedWorldNormal(input.normal, cloth));
    const float3 away = normalize(junkSkinnedWorldNormal(input.away.xyz, skin));
    const float3 held = junkSkinnedWorldPosition(input.position, skin);
    output.worldPosition = junkSkinnedWorldPosition(input.position, cloth) + swung * (1.0 - taken);
    const float outwards = dot(output.worldPosition - held, away);
    output.worldPosition += away * (clamp(outwards, -input.fit.x * NEAR, FURTHEST * (1.0 - input.fit.w)) - outwards);
    const float3 aside = normalize(junkSkinnedWorldNormal(float3(input.position.x, 0.0, input.position.z), cloth));
    const int sides = isSleeve || swayTexture.Load(int3(1, 2, 0)).w <= 0.0 ? 0 : 2;
    for (int side = 0; side < sides; ++side) {
        const Thigh resting = restingThigh(side);
        Thigh thigh;
        thigh.hip = movedEnd(resting.hip, side * 2 + 4);
        thigh.knee = movedEnd(resting.knee, side * 2 + 5);
        const float4 around = aroundThigh(resting, input.position);
        const float towards = dot(alongThigh(resting), normalize(float3(input.position.x, 0.0, input.position.z)));
        const float raised = saturate((dot(alongThigh(thigh), aside) - towards) / FULLY_RAISED);
        const float depth = max(around.w - length(around.xyz), 0.0) * (1.0 - raised);
        output.worldPosition += wayOutOfThigh(thigh, output.worldPosition, aside, depth) *
            (1.0 - swayTexture.Load(int3(side * 2 + 4, 2, 0)).y);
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
    const float4 detail = normalTexture.Sample(clothSampler, uv);
    const float2 slope = clothSlope(material, detail.xy, threads, painted.a);

    const float3 normal = normalize(smoothNormal + tangent * slope.x - bitangent * slope.y);
    const float normalDotView = max(dot(normal, toView), 1.0e-3);
    const float3 albedo = clothAlbedo(material, painted, threads);
    const float2 finish = clothFinish(material, detail, painted.a);
    const float roughness = creatorEvenRoughness(finish.x, normal);
    const float metal = finish.y;
    const float reflectance = lerp(material.finish.x, 1.0, metal);
    const float3 mirrored = lerp(float3(1.0), albedo, metal);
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
    float3 colour = albedo * (1.0 - metal) * (diffuse / JUNK_PI + surroundings) + highlights * mirrored;
    colour += sqrt(albedo) * (diffuse / JUNK_PI + surroundings) * fibres;
    colour += junkReflectedRadiance(reflect(-toView, normal), roughness) *
              junkEnvironmentBrdf(float3(reflectance), roughness, normalDotView) * mirrored * (occlusion * 0.7);
    return junkOutputColor(colour * (1.0 - material.finish.y), 1.0);
}
