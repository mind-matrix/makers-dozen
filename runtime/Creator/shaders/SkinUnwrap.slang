/// \file
/// Lays the skin of a character out in a texture as other programs know it, from the maps that `HumanSkin.slang` draws
/// it with.

#include "SkinSurface.slang"

/// As `MakersDozen::Creator::SkinUnwrap`.
struct SkinUnwrap {
    SkinMaterial skin;
    /// x: what is laid out: 0 for colours, 1 for normals, 2 for the light a place sees and its roughness.
    float4 choice;
};

[[vk::binding(0, 0)]]
ConstantBuffer<SkinUnwrap> paint;
[[vk::binding(1, 0)]]
Texture2D albedoTexture;
[[vk::binding(2, 0)]]
Texture2D surfaceTexture;
[[vk::binding(3, 0)]]
Texture2D poreTexture;
[[vk::binding(4, 0)]]
Texture2D definitionTexture;
[[vk::binding(5, 0)]]
Texture2D veinTexture;
/// r: how much of its surroundings each place sees. g: how much it blushes. b: how high it is, over
/// `HIGHEST_PLACE`.
[[vk::binding(6, 0)]]
Texture2D complexionTexture;
[[vk::binding(7, 0)]]
SamplerState linearSampler;

/// In metres.
static const float HIGHEST_PLACE = 2.5;

struct CanvasVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv;
};

[shader("vertex")]
CanvasVaryings vertexMain([[vk::location(0)]] float2 corner) {
    CanvasVaryings output;
    output.position = float4(corner, 0.0, 1.0);
    output.uv = float2(corner.x * 0.5 + 0.5, 0.5 - corner.y * 0.5);
    return output;
}

float brightness(float2 uv) {
    return dot(albedoTexture.Sample(linearSampler, uv).rgb, float3(0.35, 0.5, 0.15));
}

[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    const SkinMaterial skin = paint.skin;
    const float2 uv = input.uv;
    const float3 complexion = complexionTexture.Sample(linearSampler, uv).rgb;
    const float3 painted = albedoTexture.Sample(linearSampler, uv).rgb;
    const float4 marks = surfaceTexture.Sample(linearSampler, uv);
    const float4 pores = poreTexture.Sample(linearSampler, uv * skin.scale.z);
    const float3 muscles = definitionTexture.Sample(linearSampler, uv).rgb;
    const SkinVein vein = skinVein(
        veinTexture.Sample(linearSampler, uv), veinFullness(skin, complexion.b * HIGHEST_PLACE));
    const float around = skinBrightness(painted);
    const float2 painting =
        float2(
            brightness(uv + float2(skin.scale.x, 0.0)) - around,
            brightness(uv + float2(0.0, skin.scale.y)) - around) *
        (2.0 / around);
    const float lip = skinLip(marks);
    const float poreAmount = skin.relief.y * (1.0 - lip);
    if (paint.choice.x < 0.5) {
        return float4(skinAlbedo(skin, painted, lip, complexion.g, pores.b, poreAmount, vein.over), 1.0);
    }
    if (paint.choice.x < 1.5) {
        const float2 slope = skinMuscleSlope(muscles.rg, skin.scale.w) + vein.slope +
                             (marks.rg * 2.0 - 1.0) * skin.relief.x + (pores.rg * 2.0 - 1.0) * poreAmount -
                             painting * skin.relief.z;
        return float4(normalize(float3(-slope.x, slope.y, 1.0)) * 0.5 + 0.5, 1.0);
    }
    const float occlusion = complexion.r * (1.0 - muscles.b * skin.scale.w);
    return float4(occlusion, skinRoughness(skin, marks.a, lip, occlusion), 0.0, 1.0);
}
