/// \file
/// Human skin: colour and relief from textures painted for each character, the grain of the skin from a tile, light
/// scattered under the surface through the engine's pre-integrated lookup, light passing through the ears, and two
/// highlights, a broad one for the skin and a tight one for the oil on it.
///
/// Compiled with `CREATOR_HEAD`, it draws the head from textures of its own, whose relief holds muscles and veins as
/// well. Compiled with `CREATOR_LEAN`, light of every colour scatters off one relief, and one highlight stands for
/// both.

#include "CreatorLighting.slang"
#include "Junk/Render/Skinning.slang"
#include "SkinSurface.slang"
#include "SkinWindow.slang"

[[vk::binding(0, 2)]]
ConstantBuffer<SkinMaterial> material;
[[vk::binding(1, 2)]]
Texture2D albedoTexture;
/// As `SkinRelief.slang` paints it.
[[vk::binding(2, 2)]]
Texture2D reliefTexture;
/// The slopes of the grain of the skin. rg: of the pits of a face, or the crinkles of a body. ba: of the furrows of
/// both.
[[vk::binding(3, 2)]]
Texture2D grainTexture;
[[vk::binding(4, 2)]]
Texture2D skinScatteringLookup;
[[vk::binding(5, 2)]]
SamplerState albedoSampler;
[[vk::binding(6, 2)]]
SamplerState grainSampler;
[[vk::binding(7, 2)]]
SamplerState lookupSampler;
/// Two texels per muscle. The first: how far it is behind the body, and how far it swells where it is thickest, in
/// metres. The second: how far it bunches up towards the end it holds on to, and how tense it is.
[[vk::binding(8, 2)]]
Texture2D muscleTexture;
#if !CREATOR_HEAD
/// What the mesh cannot hold of the muscles under the skin. rg: how steeply they rise along the tangent and the
/// bitangent. b: how much light their hollows keep from the skin.
[[vk::binding(9, 2)]]
Texture2D definitionTexture;
/// The veins under the skin, as `VeinCanvas.slang` paints them.
[[vk::binding(10, 2)]]
Texture2D veinTexture;
#endif

/// The share of its shine that skin keeps where hair covers it.
static const float SHINE_UNDER_HAIR = 0.15;
/// The same as `STEEPEST` in `training/creator_export/muscles.py`, for the largest slope a vertex holds.
static const float STEEPEST = 60.0;
/// The same as `STEEPEST_ALONG` there.
static const float STEEPEST_ALONG = 60.0;
/// How much more clearly a muscle shows that is as tense as can be.
static const float TENSE_SHOWS = 0.7;

struct SkinVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
    [[vk::location(JUNK_LOCATION_TANGENT)]] float4 tangent;
    [[vk::location(JUNK_LOCATION_TEXCOORD0)]] float2 texCoord0;
    /// x: occlusion. y: thinness. z: curvature.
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

/// What the light depends on is taken from where the triangle covers the pixel, so that the edge of a sliver is not lit
/// as if it reached the middle of the pixel. What is compared between pixels is not.
struct SkinVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] centroid float3 worldPosition;
    [[vk::location(1)]] centroid float3 worldNormal;
    [[vk::location(2)]] centroid float4 worldTangent;
    /// xy: the place in the painted textures. zw: in the tile of the grain.
    [[vk::location(3)]] float4 texCoord0;
    /// As `SkinVertex` has it.
    [[vk::location(4)]] centroid float4 complexion;
    /// x: how tense the muscle under the skin is. y: how full the veins are.
    [[vk::location(5)]] centroid float2 body;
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
#if CREATOR_HEAD
    const float2 painted = headFromSkin(input.texCoord0);
#else
    const float2 painted = input.texCoord0;
#endif
    output.texCoord0 = float4(painted, input.texCoord0 * material.relief.z);
    output.complexion = input.complexion;
    output.body = float2(state.y * saturate(follows * 3.0), veinFullness(material, output.worldPosition.y));
    return output;
}

static const float SKIN_REFLECTANCE = 0.028;
/// How much smoother than the skin the oil on it is, its share of the shine, and how rough one highlight is that stands
/// for both.
static const float OIL_ROUGHNESS = 0.62;
static const float OIL_SHARE = 0.20;
static const float LEAN_ROUGHNESS = 0.90;
static const float2 LOOKUP_SIZE = float2(64.0, 32.0);
static const float3 SHADOW_POWER = float3(0.88, 0.97, 1.0);
static const float3 THROUGH_COLOUR = float3(1.0, 0.24, 0.10);

float3 tilted(float3 normal, float3 tangent, float3 bitangent, float2 slope) {
    return normalize(normal - tangent * slope.x - bitangent * slope.y);
}

/// How much of the light around gets to skin of the colour `albedo` that sees the share `occlusion` of its
/// surroundings, with what the skin around sends on to it, as Jimenez et al. fit it in "Practical Realtime Strategies
/// for Accurate Indirect Occlusion".
float3 withBounces(float occlusion, float3 albedo) {
    const float3 a = 2.0404 * albedo - 0.3324;
    const float3 b = -4.7951 * albedo + 0.6417;
    const float3 c = 2.7552 * albedo + 0.6903;
    return max(float3(occlusion), ((occlusion * a + b) * occlusion + c) * occlusion);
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
    const float2 uv = input.texCoord0.xy;
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const float3 meshNormal = normalize(input.worldNormal);
    const float3 meshTangent = normalize(input.worldTangent.xyz - meshNormal * dot(meshNormal, input.worldTangent.xyz));
#if CREATOR_HEAD
    const float3 smoothNormal = meshNormal;
    const float overVein = 0.0;
    const float occlusion = input.complexion.x;
#else
    const float3 muscles = definitionTexture.Sample(albedoSampler, uv).rgb;
    const float defined = material.relief.w * (1.0 + TENSE_SHOWS * input.body.x);
    const SkinVein vein = skinVein(veinTexture.Sample(albedoSampler, uv), input.body.y);
    const float3 smoothNormal = tilted(
        meshNormal, meshTangent, cross(meshNormal, meshTangent) * input.worldTangent.w,
        skinMuscleSlope(muscles.rg, defined) + vein.slope);
    const float overVein = vein.over;
    const float occlusion = input.complexion.x * (1.0 - muscles.b * defined);
#endif
    const float3 tangent = normalize(meshTangent - smoothNormal * dot(smoothNormal, meshTangent));
    const float3 bitangent = cross(smoothNormal, tangent) * input.worldTangent.w;

    const float4 skin = albedoTexture.Sample(albedoSampler, uv);
    const float4 relief = reliefTexture.Sample(albedoSampler, uv);
    const float2 folds = skinFolds(relief);
    const float2 grain = skinGrain(material, relief, grainTexture.Sample(grainSampler, input.texCoord0.zw));
    const float3 normal = tilted(smoothNormal, tangent, bitangent, folds + grain);
    const float normalDotView = max(dot(normal, toView), 1.0e-3);

    const float3 albedo = skinAlbedo(material, skin.rgb, overVein);
    const float3 tintedOcclusion = withBounces(occlusion, albedo);
    const float curvature = input.complexion.z;
    const float amount = material.surface.y;
    const float roughness = skinRoughness(relief, occlusion);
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
        const float3 incident = junkIncidentLight(light, input.worldPosition, toLight);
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
    const float fuzz = pow(1.0 - normalDotView, 3.5) * 0.05;
    float3 colour = albedo * (diffuse / JUNK_PI + around3 * tintedOcclusion);
    colour += (highlights + mirroredLight * mirrored) * material.surface.x;
    colour += around3 * fuzz * occlusion;
    colour += through * THROUGH_COLOUR * (sqrt(albedo) * input.complexion.y * material.pigment.a / JUNK_PI);
    return junkOutputColor(colour, 1.0);
}
