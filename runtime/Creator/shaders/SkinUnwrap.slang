/// \file
/// Lays the skin of a character out in a texture as other programs know it, from the maps that `HumanSkin.slang` draws
/// it with.

#include "SkinSurface.slang"
#include "SkinWindow.slang"

/// As `MakersDozen::Creator::SkinUnwrap`.
struct SkinUnwrap {
    SkinMaterial skin;
    /// x: what is laid out: 0 for colours, 1 for normals, 2 for the light a place sees and its roughness.
    float4 choice;
};

[[vk::binding(0, 0)]]
ConstantBuffer<SkinUnwrap> paint;
/// The colour and the relief of the body, and those of the head.
[[vk::binding(1, 0)]]
Texture2D albedoTexture;
[[vk::binding(2, 0)]]
Texture2D reliefTexture;
[[vk::binding(3, 0)]]
Texture2D headAlbedoTexture;
[[vk::binding(4, 0)]]
Texture2D headReliefTexture;
[[vk::binding(5, 0)]]
Texture2D definitionTexture;
[[vk::binding(6, 0)]]
Texture2D veinTexture;
/// r: how much of its surroundings each place sees. g: 1 on the head. b: how high it is, over `HIGHEST_PLACE`.
[[vk::binding(7, 0)]]
Texture2D complexionTexture;
[[vk::binding(8, 0)]]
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

[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    const SkinMaterial skin = paint.skin;
    const float2 uv = input.uv;
    const float2 onHead = headFromSkin(uv);
    const float3 complexion = complexionTexture.Sample(linearSampler, uv).rgb;
    const float isHead = step(0.5, complexion.g);
    const float3 painted =
        lerp(albedoTexture.Sample(linearSampler, uv).rgb, headAlbedoTexture.Sample(linearSampler, onHead).rgb, isHead);
    const float4 relief =
        lerp(reliefTexture.Sample(linearSampler, uv), headReliefTexture.Sample(linearSampler, onHead), isHead);
    const float3 muscles = definitionTexture.Sample(linearSampler, uv).rgb * (1.0 - isHead);
    const SkinVein vein = skinVein(
        veinTexture.Sample(linearSampler, uv), veinFullness(skin, complexion.b * HIGHEST_PLACE));
    if (paint.choice.x < 0.5) {
        return float4(skinAlbedo(skin, painted, vein.over * (1.0 - isHead)), 1.0);
    }
    if (paint.choice.x < 1.5) {
        const float2 slope = (skinMuscleSlope(muscles.rg, skin.relief.w) + vein.slope) * (1.0 - isHead) +
                             skinFolds(relief);
        return float4(normalize(float3(-slope.x, slope.y, 1.0)) * 0.5 + 0.5, 1.0);
    }
    const float occlusion = complexion.r * (1.0 - muscles.b * skin.relief.w);
    return float4(occlusion, skinRoughness(relief, occlusion), 0.0, 1.0);
}
