/// \file
/// Paints a character's skin into its texture: blends photographed skins, whose colour is stored coarsely and whose
/// fine detail is stored as a few images all of them share, then adds what hair, brows and freckles do to skin.

static const uint MOST_BLENDED = 12;

/// As `MakersDozen::Creator::SkinPaint`.
struct SkinPaint {
    float4 tones[MOST_BLENDED];
    float4 details;
    float4 detailColour;
    float4 hair;
    float4 scalp;
    float4 beard;
    float4 marks;
};

[[vk::binding(0, 0)]]
ConstantBuffer<SkinPaint> paint;
[[vk::binding(1, 0)]]
Texture2D tonesTexture;
[[vk::binding(2, 0)]]
Texture2D detailTexture;
[[vk::binding(3, 0)]]
Texture2D marksTexture;
[[vk::binding(4, 0)]]
Texture2D regionsTexture;
[[vk::binding(5, 0)]]
SamplerState linearSampler;

static const float2 TILES = float2(6.0, 3.0);
static const float2 TILE_TEXELS = float2(256.0, 256.0);
static const float3 SPOT_COLOUR = float3(0.139, 0.042, 0.018);
static const float SOFT_EDGE = 0.14;
static const float SPOT_EDGE = 0.10;
static const float SPOT_COVER = 0.46;
static const float SHADE_AMONG_ROOTS = 0.40;
static const float SHADE_REACH = 0.35;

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

/// How much of a hair region shows that is kept from `from`, its edge broken up where single hairs grow.
float grown(float region, float hairs, float from) {
    const float ragged = region + (hairs - 0.3) * 0.12 * smoothstep(0.02, 0.2, region);
    return smoothstep(from - SOFT_EDGE, from + SOFT_EDGE, ragged) * smoothstep(0.0, 0.45, region);
}

/// The colour of the skin and, in alpha, how much of it is free of hair.
[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    const float2 inTile = clamp(input.uv, 0.5 / TILE_TEXELS, 1.0 - 0.5 / TILE_TEXELS) / TILES;
    float3 light = float3(0.0);
    const uint blended = uint(paint.details.w + 0.5);
    for (uint index = 0; index < blended; ++index) {
        const float3 tone = tonesTexture.SampleLevel(linearSampler, paint.tones[index].xy + inTile, 0.0).rgb;
        light += log(max(tone, float3(1.0e-3))) * paint.tones[index].z;
    }
    const float3 folded = (detailTexture.SampleLevel(linearSampler, input.uv, 0.0).rgb * 255.0 - 128.0) / 127.0;
    light += paint.detailColour.rgb * dot(folded * abs(folded), paint.details.xyz);
    float3 colour = exp(light);

    const float3 marks = marksTexture.SampleLevel(linearSampler, input.uv, 0.0).rgb;
    const float4 regions = regionsTexture.SampleLevel(linearSampler, input.uv, 0.0);
    const float spots = max(paint.marks.y, paint.marks.z * regions.a);
    const float spot = saturate((marks.b - 1.0 + spots) / SPOT_EDGE) * SPOT_COVER;
    colour = lerp(colour, min(SPOT_COLOUR, colour), spot);

    const float deep = smoothstep(0.1, 0.7, regions.r);
    const float scalp =
        grown(regions.r, marks.r, paint.scalp.z) * (paint.scalp.x * deep * deep + paint.scalp.y * deep * marks.r);
    const float stubbly = lerp(paint.beard.w, 1.0, grown(regions.g, marks.g, paint.beard.z));
    const float beard = stubbly * smoothstep(0.0, 0.6, regions.g) * (paint.beard.x + paint.beard.y * marks.g);
    const float brow = regions.b * paint.marks.x;
    const float behindEdge = smoothstep(0.0, SHADE_REACH, regions.r - paint.scalp.z + (marks.r - 0.3) * 0.12);
    const float dark = saturate(1.0 - 1.4 * dot(paint.hair.rgb, float3(0.30, 0.59, 0.11)));
    const float under = saturate(scalp) * paint.scalp.w * behindEdge * behindEdge * dark;
    colour = colour * pow(min(paint.hair.rgb * SHADE_AMONG_ROOTS / max(colour, float3(1.0e-3)), float3(1.0)), under);
    const float cover = 1.0 - (1.0 - saturate(scalp)) * (1.0 - saturate(beard)) * (1.0 - saturate(brow));
    return float4(lerp(colour, min(paint.hair.rgb, colour), cover), 1.0 - cover);
}
