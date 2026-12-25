/// \file
/// The colour of a character's skin at a place in its texture: photographed skins, whose colour is stored coarsely and
/// whose fine detail is stored as a few images all of them share, are blended, and hair, brows and freckles added. A
/// shader that paints a mark into the skin defines `SKIN_MARK` as 1.

#pragma once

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

#if SKIN_MARK
#include "Print.slang"

/// As `MakersDozen::Creator::MarkPaint`.
struct MarkPaint {
    SkinPaint skin;
    PrintPaint print;
    float4 middle;
    float4 stretch;
    float4 look;
};

[[vk::binding(0, 0)]]
ConstantBuffer<MarkPaint> mark;
#define SKIN_PAINT mark.skin
#else
[[vk::binding(0, 0)]]
ConstantBuffer<SkinPaint> paint;
#define SKIN_PAINT paint
#endif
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

/// How much of a hair region shows that is kept from `from`, its edge broken up where single hairs grow.
float grown(float region, float hairs, float from) {
    const float ragged = region + (hairs - 0.3) * 0.12 * smoothstep(0.02, 0.2, region);
    return smoothstep(from - SOFT_EDGE, from + SOFT_EDGE, ragged) * smoothstep(0.0, 0.45, region);
}

/// The colour of the skin without its hair.
float3 bareSkin(float2 uv) {
    const float2 inTile = clamp(uv, 0.5 / TILE_TEXELS, 1.0 - 0.5 / TILE_TEXELS) / TILES;
    float3 light = float3(0.0);
    const uint blended = uint(SKIN_PAINT.details.w + 0.5);
    for (uint index = 0; index < blended; ++index) {
        const float3 tone = tonesTexture.SampleLevel(linearSampler, SKIN_PAINT.tones[index].xy + inTile, 0.0).rgb;
        light += log(max(tone, float3(1.0e-3))) * SKIN_PAINT.tones[index].z;
    }
    const float3 folded = (detailTexture.SampleLevel(linearSampler, uv, 0.0).rgb * 255.0 - 128.0) / 127.0;
    light += SKIN_PAINT.detailColour.rgb * dot(folded * abs(folded), SKIN_PAINT.details.xyz);
    const float3 colour = exp(light);
    const float spotted = marksTexture.SampleLevel(linearSampler, uv, 0.0).b;
    const float spots = max(SKIN_PAINT.marks.y, SKIN_PAINT.marks.z * regionsTexture.SampleLevel(linearSampler, uv, 0.0).a);
    const float spot = saturate((spotted - 1.0 + spots) / SPOT_EDGE) * SPOT_COVER;
    return lerp(colour, min(SPOT_COLOUR, colour), spot);
}

/// Skin of the colour `colour` with the hair that grows from it and, in alpha, how much of it is free of hair.
float4 withHair(float3 colour, float2 uv) {
    const float2 marks = marksTexture.SampleLevel(linearSampler, uv, 0.0).rg;
    const float4 regions = regionsTexture.SampleLevel(linearSampler, uv, 0.0);
    const float deep = smoothstep(0.1, 0.7, regions.r);
    const float scalp =
        grown(regions.r, marks.r, SKIN_PAINT.scalp.z) * (SKIN_PAINT.scalp.x * deep * deep + SKIN_PAINT.scalp.y * deep * marks.r);
    const float stubbly = lerp(SKIN_PAINT.beard.w, 1.0, grown(regions.g, marks.g, SKIN_PAINT.beard.z));
    const float beard = stubbly * smoothstep(0.0, 0.6, regions.g) * (SKIN_PAINT.beard.x + SKIN_PAINT.beard.y * marks.g);
    const float brow = regions.b * SKIN_PAINT.marks.x;
    const float behindEdge = smoothstep(0.0, SHADE_REACH, regions.r - SKIN_PAINT.scalp.z + (marks.r - 0.3) * 0.12);
    const float dark = saturate(1.0 - 1.4 * dot(SKIN_PAINT.hair.rgb, float3(0.30, 0.59, 0.11)));
    const float under = saturate(scalp) * SKIN_PAINT.scalp.w * behindEdge * behindEdge * dark;
    const float3 shaded =
        colour * pow(min(SKIN_PAINT.hair.rgb * SHADE_AMONG_ROOTS / max(colour, float3(1.0e-3)), float3(1.0)), under);
    const float cover = 1.0 - (1.0 - saturate(scalp)) * (1.0 - saturate(beard)) * (1.0 - saturate(brow));
    return float4(lerp(shaded, min(SKIN_PAINT.hair.rgb, shaded), cover), 1.0 - cover);
}
