/// \file
/// Human skin: albedo from a painted texture, fine relief from the albedo itself, a wrinkle map and tiled pores, light
/// scattered under the surface through the engine's pre-integrated lookup, light passing through the ears, and two
/// highlights, a broad one for the skin and a tight one for the oil on it.

#include "CreatorLighting.slang"
#include "Junk/Render/Skinning.slang"

struct SkinMaterial {
    /// rgb: what the painted colour is multiplied by. a: how much light passes through thin parts.
    float4 pigment;
    /// rgb: the colour the lips lean to. a: by how much.
    float4 lips;
    /// x: strength of the wrinkle map. y: of the pores. z: of the relief read from the albedo. w: of the blush.
    float4 relief;
    /// x: roughness. y: how much the wrinkle map's matt areas add to it. z: how strongly the skin mirrors light, 1
    /// being skin's own. w: how much of the scattering is applied.
    float4 surface;
    /// xy: one texel of the albedo. z: how many times the pores repeat across the texture. w: how clearly the muscles
    /// show.
    float4 scale;
};

[[vk::binding(0, 2)]]
ConstantBuffer<SkinMaterial> material;
[[vk::binding(1, 2)]]
Texture2D albedoTexture;
[[vk::binding(2, 2)]]
Texture2D surfaceTexture;
[[vk::binding(3, 2)]]
Texture2D poreTexture;
[[vk::binding(4, 2)]]
Texture2D skinScatteringLookup;
[[vk::binding(5, 2)]]
SamplerState albedoSampler;
[[vk::binding(6, 2)]]
SamplerState poreSampler;
[[vk::binding(7, 2)]]
SamplerState lookupSampler;
/// A texel per muscle: how far it is behind the body, and how far it swells where it is thickest, in metres.
[[vk::binding(8, 2)]]
Texture2D muscleTexture;

/// What the mesh cannot hold of the muscles under the skin. rg: how steeply they rise along the tangent and the
/// bitangent. b: how much light their hollows keep from the skin.
[[vk::binding(9, 2)]]
Texture2D definitionTexture;

/// The same as `STEEPEST` in `training/creator_export/anatomy.py`, for the largest slope `definitionTexture` holds.
static const float STEEPEST_MUSCLE = 0.75;
/// The same as `STEEPEST` in `training/creator_export/muscles.py`, for the largest slope a vertex holds.
static const float STEEPEST = 60.0;

struct SkinVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
    [[vk::location(JUNK_LOCATION_TANGENT)]] float4 tangent;
    [[vk::location(JUNK_LOCATION_TEXCOORD0)]] float2 texCoord0;
    [[vk::location(JUNK_LOCATION_JOINTS0)]] uint4 joints0;
    [[vk::location(JUNK_LOCATION_WEIGHTS0)]] float4 weights0;
    /// x: occlusion. y: thinness. z: curvature. w: blush.
    [[vk::location(JUNK_LOCATION_CUSTOM0)]] float4 complexion;
    /// x: the muscle under the skin. y: how far behind its place clothes put the skin, up to 255; 0 for bare skin.
    [[vk::location(JUNK_LOCATION_CUSTOM1)]] uint4 muscle;
    /// x: how much the skin follows its muscle. yz: how steeply that rises along the tangent and the bitangent, over
    /// `STEEPEST`.
    [[vk::location(JUNK_LOCATION_CUSTOM2)]] float4 follow;
};

struct SkinVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] float3 worldNormal;
    [[vk::location(2)]] float4 worldTangent;
    [[vk::location(3)]] float2 texCoord0;
    /// As `SkinVertex` has it.
    [[vk::location(4)]] float4 complexion;
};

[shader("vertex")]
SkinVaryings vertexMain(SkinVertex input) {
    SkinVaryings output;
    const float4x4 skin = junkSkinMatrix(input.joints0, input.weights0);
    const bool isCovered = input.muscle.y > 0;
    const float4 flexed = muscleTexture.Load(int3(int(input.muscle.x), 0, 0)) * (isCovered ? 0.0 : 1.0);
    const float follows = input.follow.x;
    const float2 slope = input.follow.yz * (STEEPEST * flexed.w);
    const float3 bitangent = cross(input.normal, input.tangent.xyz) * input.tangent.w;
    const float3 normal = input.normal - input.tangent.xyz * slope.x - bitangent * slope.y;
    output.worldPosition =
        junkSkinnedWorldPosition(input.position + input.normal * (flexed.w * follows), skin) + flexed.xyz * follows;
    output.worldNormal = junkSkinnedWorldNormal(normal, skin);
    output.worldTangent = float4(junkSkinnedWorldTangent(input.tangent.xyz, skin), input.tangent.w);
    output.position = creatorPositionBehind(output.worldPosition, float(input.muscle.y) / 255.0);
    output.texCoord0 = input.texCoord0;
    output.complexion = input.complexion;
    return output;
}

static const float SKIN_REFLECTANCE = 0.028;
static const float2 LOOKUP_SIZE = float2(64.0, 32.0);
static const float3 SHADOW_POWER = float3(0.88, 0.97, 1.0);
static const float3 THROUGH_COLOUR = float3(1.0, 0.24, 0.10);

float3 tilted(float3 normal, float3 tangent, float3 bitangent, float2 slope) {
    return normalize(normal - tangent * slope.x - bitangent * slope.y);
}

float brightness(float2 uv) {
    return dot(albedoTexture.Sample(albedoSampler, uv).rgb, float3(0.35, 0.5, 0.15));
}

float3 scattered(float3 cosines, float curvature) {
    const float3 u = (saturate(cosines * 0.5 + 0.5) * (LOOKUP_SIZE.x - 1.0) + 0.5) / LOOKUP_SIZE.x;
    const float v = (curvature * (LOOKUP_SIZE.y - 1.0) + 0.5) / LOOKUP_SIZE.y;
    return float3(
        skinScatteringLookup.SampleLevel(lookupSampler, float2(u.r, v), 0.0).r,
        skinScatteringLookup.SampleLevel(lookupSampler, float2(u.g, v), 0.0).g,
        skinScatteringLookup.SampleLevel(lookupSampler, float2(u.b, v), 0.0).b);
}

[shader("fragment")]
float4 fragmentMain(SkinVaryings input) : SV_Target0 {
    const float2 uv = input.texCoord0;
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const float3 meshNormal = normalize(input.worldNormal);
    const float3 meshTangent = normalize(input.worldTangent.xyz - meshNormal * dot(meshNormal, input.worldTangent.xyz));
    const float3 muscles = definitionTexture.Sample(albedoSampler, uv).rgb;
    const float3 smoothNormal = tilted(
        meshNormal, meshTangent, cross(meshNormal, meshTangent) * input.worldTangent.w,
        (muscles.rg * 255.0 - 128.0) * (STEEPEST_MUSCLE / 127.0 * material.scale.w));
    const float3 tangent = normalize(meshTangent - smoothNormal * dot(smoothNormal, meshTangent));
    const float3 bitangent = cross(smoothNormal, tangent) * input.worldTangent.w;

    const float3 painted = albedoTexture.Sample(albedoSampler, uv).rgb;
    const float4 marks = surfaceTexture.Sample(albedoSampler, uv);
    const float2 poreUv = uv * material.scale.z;
    const float4 pores = poreTexture.Sample(poreSampler, poreUv);
    const float2 texel = material.scale.xy;
    const float around = max(dot(painted, float3(0.35, 0.5, 0.15)), 0.02);
    const float2 painting =
        float2(
            brightness(uv + float2(texel.x, 0.0)) - around, brightness(uv + float2(0.0, texel.y)) - around) *
        (2.0 / around);
    const float lip = saturate(marks.b * 2.0 - 1.0);
    const float poreAmount = material.relief.y * (1.0 - lip);
    const float2 folds = (marks.rg * 2.0 - 1.0) * material.relief.x;
    const float2 grain = (pores.rg * 2.0 - 1.0) * poreAmount - painting * material.relief.z;
    const float3 normal = tilted(smoothNormal, tangent, bitangent, folds + grain);
    const float normalDotView = max(dot(normal, toView), 1.0e-3);

    float3 albedo = painted * material.pigment.rgb;
    albedo = lerp(albedo, albedo * float3(1.10, 0.70, 0.68), saturate(input.complexion.w * material.relief.w));
    albedo = lerp(albedo, material.lips.rgb * (0.4 + 0.6 * around / 0.35), lip * material.lips.a);
    albedo *= lerp(1.0, 0.72 + 0.28 * pores.b, saturate(poreAmount));

    const float occlusion = input.complexion.x * (1.0 - muscles.b * material.scale.w);
    const float3 tintedOcclusion = pow(occlusion, float3(0.72, 1.0, 1.1));
    const float curvature = input.complexion.z;
    const float amount = material.surface.w;
    const float roughness = clamp(
        material.surface.x + marks.a * material.surface.y - lip * 0.10 + (1.0 - occlusion) * 0.10, 0.18, 0.95);
    const float oil = roughness * 0.62;
    const float3 redNormal = tilted(smoothNormal, tangent, bitangent, folds * 0.75 + grain * 0.15);
    const float3 greenNormal = tilted(smoothNormal, tangent, bitangent, folds * 0.90 + grain * 0.50);
    const float mirrored = creatorMirrorOcclusion(normalDotView, occlusion, roughness);

    float3 diffuse = float3(0.0);
    float highlight = 0.0;
    float3 highlights = float3(0.0);
    float3 through = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight light = junkFrame.lights[index];
        float3 toLight;
        const float3 incident = junkIncidentLight(light, input.worldPosition, toLight);
        const float shadow = creatorShadow(light, input.worldPosition, smoothNormal, 3);
        const float shade = light.color.w < 0.5 ? saturate(occlusion * 1.6) : shadow;
        const float normalDotLight = dot(normal, toLight);
        const float3 cosines = float3(dot(redNormal, toLight), dot(greenNormal, toLight), normalDotLight);
        const float3 spread = lerp(float3(saturate(normalDotLight)), scattered(cosines, curvature), amount);
        diffuse += incident * spread * pow(shade, lerp(float3(1.0), SHADOW_POWER, amount));
        const float behind = saturate(-dot(smoothNormal, toLight) * 0.7 + 0.45);
        const float forward = 0.5 + 0.5 * pow(saturate(dot(toView, -toLight)), 3.0);
        through += incident * behind * forward * max(shade, 0.35);
        if (normalDotLight > 0.0) {
            const float3 halfway = normalize(toLight + toView);
            const float normalDotHalf = saturate(dot(normal, halfway));
            const float fresnel = creatorFresnel(SKIN_REFLECTANCE, dot(toView, halfway));
            highlight = 0.80 * creatorHighlight(roughness, normalDotLight, normalDotView, normalDotHalf) +
                        0.20 * creatorHighlight(oil, normalDotLight, normalDotView, normalDotHalf);
            highlights += incident * shade * (highlight * fresnel * normalDotLight * mirrored);
        }
    }
    const float3 around3 = float3(
        junkAmbientLight(redNormal).r, junkAmbientLight(greenNormal).g, junkAmbientLight(normal).b);
    const float3 mirror = reflect(-toView, normal);
    const float3 mirroredLight = 0.80 * junkReflectedRadiance(mirror, roughness) *
                                     junkEnvironmentBrdf(float3(SKIN_REFLECTANCE), roughness, normalDotView) +
                                 0.20 * junkReflectedRadiance(mirror, oil) *
                                     junkEnvironmentBrdf(float3(SKIN_REFLECTANCE), oil, normalDotView);
    const float fuzz = pow(1.0 - normalDotView, 3.5) * 0.05 * (1.0 - lip);
    float3 colour = albedo * (diffuse / JUNK_PI + around3 * tintedOcclusion);
    colour += (highlights + mirroredLight * mirrored) * material.surface.z;
    colour += around3 * fuzz * occlusion;
    colour += through * THROUGH_COLOUR * (sqrt(albedo) * input.complexion.y * material.pigment.a / JUNK_PI);
    return junkOutputColor(colour, 0.0);
}
