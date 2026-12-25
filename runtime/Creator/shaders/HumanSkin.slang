/// \file
/// Human skin: albedo from a painted texture, fine relief from the albedo itself, a wrinkle map and tiled pores, light
/// scattered under the surface through the engine's pre-integrated lookup, light passing through the ears, and two
/// highlights, a broad one for the skin and a tight one for the oil on it.
///
/// Compiled with `CREATOR_LEAN`, light of every colour scatters off one relief, that of the albedo is left out, and one
/// highlight stands for both.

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
    /// x: how full the veins are level with the heart. y: how much fuller they are far below it. z: the height of the
    /// heart in the world. w: how strongly they tint the skin.
    float4 veins;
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
/// Two texels per muscle. The first: how far it is behind the body, and how far it swells where it is thickest, in
/// metres. The second: how far it bunches up towards the end it holds on to, and how tense it is.
[[vk::binding(8, 2)]]
Texture2D muscleTexture;

/// What the mesh cannot hold of the muscles under the skin. rg: how steeply they rise along the tangent and the
/// bitangent. b: how much light their hollows keep from the skin.
[[vk::binding(9, 2)]]
Texture2D definitionTexture;

/// The veins under the skin. rg: the way to the middle of the closest one along the tangent and the bitangent, over
/// `VEIN_REACH`. b: its width over `WIDEST_VEIN`, fading out beside it. a: how full the veins have to be for it to show.
[[vk::binding(10, 2)]]
Texture2D veinTexture;

/// The share of its shine that skin keeps where hair covers it.
static const float SHINE_UNDER_HAIR = 0.15;
/// The same as `STEEPEST` in `training/creator_export/anatomy.py`, for the largest slope `definitionTexture` holds.
static const float STEEPEST_MUSCLE = 0.75;
/// The same as `STEEPEST` in `training/creator_export/muscles.py`, for the largest slope a vertex holds.
static const float STEEPEST = 60.0;
/// The same as `STEEPEST_ALONG` there.
static const float STEEPEST_ALONG = 60.0;
/// The same as `REACH` and `WIDEST` in `training/creator_export/veins.py`, in metres.
static const float VEIN_REACH = 0.008;
static const float WIDEST_VEIN = 0.004;
/// How far below the heart veins are as full as they get, in metres, how much fuller than its threshold a vein has to
/// be to stand out fully, and how high it stands out then, as a share of its width.
static const float VEINS_FULL_BELOW = 0.6;
static const float VEIN_RISES = 0.35;
static const float VEIN_HEIGHT = 0.26;
/// How much more clearly a muscle shows that is as tense as can be.
static const float TENSE_SHOWS = 0.7;

struct SkinVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
    [[vk::location(JUNK_LOCATION_TANGENT)]] float4 tangent;
    [[vk::location(JUNK_LOCATION_TEXCOORD0)]] float2 texCoord0;
    /// x: occlusion. y: thinness. z: curvature. w: blush.
    [[vk::location(JUNK_LOCATION_CUSTOM0)]] float4 complexion;
    /// x: the muscle under the skin. y: how far behind its place clothes put the skin, up to 255; 0 for bare skin. zw:
    /// how fast the place along the muscle changes along the tangent and the bitangent, from 128 on, over
    /// `STEEPEST_ALONG`.
    [[vk::location(JUNK_LOCATION_CUSTOM1)]] uint4 muscle;
    /// x: how much the skin follows its muscle. yz: how steeply that rises along the tangent and the bitangent, over
    /// `STEEPEST`. w: the place along the muscle, from -1 at the end it holds on to, to 1 at the one it pulls.
    [[vk::location(JUNK_LOCATION_CUSTOM2)]] float4 follow;
    /// The joints that move the skin and their weights, as `junkSkinMatrixOfPairs` reads them.
    [[vk::location(JUNK_LOCATION_CUSTOM3)]] uint4 joints;
    [[vk::location(JUNK_LOCATION_CUSTOM4)]] uint4 weights;
};

struct SkinVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] float3 worldNormal;
    [[vk::location(2)]] float4 worldTangent;
    [[vk::location(3)]] float2 texCoord0;
    /// As `SkinVertex` has it.
    [[vk::location(4)]] float4 complexion;
    /// x: how tense the muscle under the skin is. y: how full the veins are.
    [[vk::location(5)]] float2 body;
};

[shader("vertex")]
SkinVaryings vertexMain(SkinVertex input) {
    SkinVaryings output;
    const float4x4 skin = junkSkinMatrixOfPairs(input.joints, input.weights);
    const bool isCovered = input.muscle.y > 0;
    const float shows = isCovered ? 0.0 : 1.0;
    const float4 flexed = muscleTexture.Load(int3(int(input.muscle.x), 0, 0)) * shows;
    const float2 state = muscleTexture.Load(int3(int(input.muscle.x), 1, 0)).xy * shows;
    const float follows = input.follow.x;
    const float bunched = 1.0 - state.x * input.follow.w;
    const float2 along = (float2(input.muscle.zw) - 128.0) * (STEEPEST_ALONG / 127.0);
    const float swelling = flexed.w * follows * bunched;
    const float2 slope = (input.follow.yz * (STEEPEST * bunched) - along * (state.x * follows)) * flexed.w;
    const float3 bitangent = cross(input.normal, input.tangent.xyz) * input.tangent.w;
    const float3 normal = input.normal - input.tangent.xyz * slope.x - bitangent * slope.y;
    output.worldPosition =
        junkSkinnedWorldPosition(input.position + input.normal * swelling, skin) + flexed.xyz * follows;
    output.worldNormal = junkSkinnedWorldNormal(normal, skin);
    output.worldTangent = float4(junkSkinnedWorldTangent(input.tangent.xyz, skin), input.tangent.w);
    output.position = creatorPositionBehind(output.worldPosition, float(input.muscle.y) / 255.0);
    output.texCoord0 = input.texCoord0;
    output.complexion = input.complexion;
    const float below = clamp((material.veins.z - output.worldPosition.y) / VEINS_FULL_BELOW, -1.0, 1.0);
    output.body = float2(state.y * saturate(follows * 3.0), material.veins.x + material.veins.y * below);
    return output;
}

static const float SKIN_REFLECTANCE = 0.028;
/// How much smoother than the skin the oil on it is, its share of the shine, and how rough one highlight is that stands
/// for both.
static const float OIL_ROUGHNESS = 0.62;
static const float OIL_SHARE = 0.20;
static const float LEAN_ROUGHNESS = 0.90;
static const float3 VEIN_TINT = float3(0.80, 0.93, 1.0);
static const float2 LOOKUP_SIZE = float2(64.0, 32.0);
static const float3 SHADOW_POWER = float3(0.88, 0.97, 1.0);
static const float3 THROUGH_COLOUR = float3(1.0, 0.24, 0.10);

float3 tilted(float3 normal, float3 tangent, float3 bitangent, float2 slope) {
    return normalize(normal - tangent * slope.x - bitangent * slope.y);
}

float brightness(float2 uv) {
    return dot(albedoTexture.Sample(albedoSampler, uv).rgb, float3(0.35, 0.5, 0.15));
}

/// The normals light is scattered by: red light travels furthest under the skin and sees the least of its relief.
struct SkinNormals {
    float3 red;
    float3 green;
    float3 blue;
};

float3 scattered(float3 cosines, float curvature) {
    const float3 u = (saturate(cosines * 0.5 + 0.5) * (LOOKUP_SIZE.x - 1.0) + 0.5) / LOOKUP_SIZE.x;
    const float v = (curvature * (LOOKUP_SIZE.y - 1.0) + 0.5) / LOOKUP_SIZE.y;
#if CREATOR_LEAN
    return skinScatteringLookup.SampleLevel(lookupSampler, float2(u.r, v), 0.0).rgb;
#else
    return float3(
        skinScatteringLookup.SampleLevel(lookupSampler, float2(u.r, v), 0.0).r,
        skinScatteringLookup.SampleLevel(lookupSampler, float2(u.g, v), 0.0).g,
        skinScatteringLookup.SampleLevel(lookupSampler, float2(u.b, v), 0.0).b);
#endif
}

float3 ambientLight(SkinNormals normals) {
#if CREATOR_LEAN
    return junkAmbientLight(normals.red);
#else
    return float3(
        junkAmbientLight(normals.red).r, junkAmbientLight(normals.green).g, junkAmbientLight(normals.blue).b);
#endif
}

float highlightOf(float roughness, float normalDotLight, float normalDotView, float normalDotHalf) {
#if CREATOR_LEAN
    return creatorHighlight(roughness * LEAN_ROUGHNESS, normalDotLight, normalDotView, normalDotHalf);
#else
    return (1.0 - OIL_SHARE) * creatorHighlight(roughness, normalDotLight, normalDotView, normalDotHalf) +
           OIL_SHARE * creatorHighlight(roughness * OIL_ROUGHNESS, normalDotLight, normalDotView, normalDotHalf);
#endif
}

float3 mirroredIn(float3 mirror, float roughness, float normalDotView) {
    return junkReflectedRadiance(mirror, roughness) *
           junkEnvironmentBrdf(float3(SKIN_REFLECTANCE), roughness, normalDotView);
}

[shader("fragment")]
float4 fragmentMain(SkinVaryings input) : SV_Target0 {
    const float2 uv = input.texCoord0;
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const float3 meshNormal = normalize(input.worldNormal);
    const float3 meshTangent = normalize(input.worldTangent.xyz - meshNormal * dot(meshNormal, input.worldTangent.xyz));
    const float3 muscles = definitionTexture.Sample(albedoSampler, uv).rgb;
    const float defined = material.scale.w * (1.0 + TENSE_SHOWS * input.body.x);
    const float4 vein = veinTexture.Sample(albedoSampler, uv);
    const float filled = saturate((input.body.y - vein.a) / VEIN_RISES);
    const float2 toVein = (vein.rg * (255.0 / 254.0) * 2.0 - 1.0) * VEIN_REACH;
    const float veinWidth = max(vein.b * WIDEST_VEIN * (1.0 + 0.6 * filled), 1.0e-4);
    const float overVein = filled * exp(-dot(toVein, toVein) / (veinWidth * veinWidth));
    const float2 veinSlope = toVein * (2.0 * VEIN_HEIGHT * overVein / veinWidth);
    const float3 smoothNormal = tilted(
        meshNormal, meshTangent, cross(meshNormal, meshTangent) * input.worldTangent.w,
        (muscles.rg * 255.0 - 128.0) * (STEEPEST_MUSCLE / 127.0 * defined) + veinSlope);
    const float3 tangent = normalize(meshTangent - smoothNormal * dot(smoothNormal, meshTangent));
    const float3 bitangent = cross(smoothNormal, tangent) * input.worldTangent.w;

    const float4 skin = albedoTexture.Sample(albedoSampler, uv);
    const float3 painted = skin.rgb;
    const float4 marks = surfaceTexture.Sample(albedoSampler, uv);
    const float2 poreUv = uv * material.scale.z;
    const float4 pores = poreTexture.Sample(poreSampler, poreUv);
    const float around = max(dot(painted, float3(0.35, 0.5, 0.15)), 0.02);
#if CREATOR_LEAN
    const float2 painting = float2(0.0);
#else
    const float2 texel = material.scale.xy;
    const float2 painting =
        float2(
            brightness(uv + float2(texel.x, 0.0)) - around, brightness(uv + float2(0.0, texel.y)) - around) *
        (2.0 / around);
#endif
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
    albedo *= lerp(float3(1.0), VEIN_TINT, overVein * material.veins.w);

    const float occlusion = input.complexion.x * (1.0 - muscles.b * defined);
    const float3 tintedOcclusion = pow(occlusion, float3(0.72, 1.0, 1.1));
    const float curvature = input.complexion.z;
    const float amount = material.surface.w;
    const float roughness = clamp(
        material.surface.x + marks.a * material.surface.y - lip * 0.10 + (1.0 - occlusion) * 0.10, 0.18, 0.95);
    SkinNormals normals;
#if CREATOR_LEAN
    normals.red = tilted(smoothNormal, tangent, bitangent, folds * 0.85 + grain * 0.40);
    normals.green = normals.red;
    normals.blue = normals.red;
#else
    normals.red = tilted(smoothNormal, tangent, bitangent, folds * 0.75 + grain * 0.15);
    normals.green = tilted(smoothNormal, tangent, bitangent, folds * 0.90 + grain * 0.50);
    normals.blue = normal;
#endif
    const float mirrored =
        creatorMirrorOcclusion(normalDotView, occlusion, roughness) * lerp(SHINE_UNDER_HAIR, 1.0, skin.a);

    float3 diffuse = float3(0.0);
    float3 highlights = float3(0.0);
    float3 through = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight light = junkFrame.lights[index];
        float3 toLight;
        const float3 incident = creatorLampLight(light, toLight);
        const float shadow = creatorShadow(light, input.worldPosition, smoothNormal, 3);
        const float shade = light.color.w < 0.5 ? saturate(occlusion * 1.6) : shadow;
        const float normalDotLight = dot(normal, toLight);
        const float3 cosines =
            float3(dot(normals.red, toLight), dot(normals.green, toLight), dot(normals.blue, toLight));
        const float3 spread = lerp(float3(saturate(normalDotLight)), scattered(cosines, curvature), amount);
        diffuse += incident * spread * pow(shade, lerp(float3(1.0), SHADOW_POWER, amount));
        const float behind = saturate(-dot(smoothNormal, toLight) * 0.7 + 0.45);
        const float forward = 0.5 + 0.5 * pow(saturate(dot(toView, -toLight)), 3.0);
        through += incident * behind * forward * max(shade, 0.35);
        if (normalDotLight > 0.0) {
            const float3 halfway = normalize(toLight + toView);
            const float normalDotHalf = saturate(dot(normal, halfway));
            const float fresnel = creatorFresnel(SKIN_REFLECTANCE, dot(toView, halfway));
            const float highlight = highlightOf(roughness, normalDotLight, normalDotView, normalDotHalf);
            highlights += incident * shade * (highlight * fresnel * normalDotLight * mirrored);
        }
    }
    const float3 around3 = ambientLight(normals);
    const float3 mirror = reflect(-toView, normal);
#if CREATOR_LEAN
    const float3 mirroredLight = mirroredIn(mirror, roughness * LEAN_ROUGHNESS, normalDotView);
#else
    const float3 mirroredLight = (1.0 - OIL_SHARE) * mirroredIn(mirror, roughness, normalDotView) +
                                 OIL_SHARE * mirroredIn(mirror, roughness * OIL_ROUGHNESS, normalDotView);
#endif
    const float fuzz = pow(1.0 - normalDotView, 3.5) * 0.05 * (1.0 - lip);
    float3 colour = albedo * (diffuse / JUNK_PI + around3 * tintedOcclusion);
    colour += (highlights + mirroredLight * mirrored) * material.surface.z;
    colour += around3 * fuzz * occlusion;
    colour += through * THROUGH_COLOUR * (sqrt(albedo) * input.complexion.y * material.pigment.a / JUNK_PI);
    return junkOutputColor(colour, 0.0);
}
