/// \file
/// The colour of a character's skin at a place on it: photographed skins, whose colour is stored coarsely and whose
/// fine detail is stored as a few images all of them share, are blended, then changed by blood, sun and age, and hair
/// and brows added. A shader that paints a mark into the skin defines `SKIN_MARK` as 1.

#pragma once

#include "SkinWear.slang"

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
Texture2D grainTexture;
[[vk::binding(6, 0)]]
Texture2D linesTexture;
[[vk::binding(7, 0)]]
Texture2D zonesTexture;
[[vk::binding(8, 0)]]
Texture2D finishTexture;
[[vk::binding(9, 0)]]
Texture2D placesTexture;
[[vk::binding(10, 0)]]
Texture2D cloudsTexture;
[[vk::binding(11, 0)]]
SamplerState linearSampler;

static const float2 TILES = float2(6.0, 3.0);
static const float2 TILE_TEXELS = float2(256.0, 256.0);
static const float SOFT_EDGE = 0.14;
static const float SHADE_AMONG_ROOTS = 0.40;
static const float SHADE_REACH = 0.35;
/// How dark the roots of the lashes are, as a share of the colour of the hair.
static const float LASHES_DARKER = 0.35;
/// What the moist edges of the lids take from light of each colour.
static const float3 LID_ABSORBS = float3(0.03, 0.30, 0.25);

/// How much of a hair region shows that is kept from `from`, its edge broken up where single hairs grow.
float grown(float region, float hairs, float from) {
    const float ragged = region + (hairs - 0.3) * 0.12 * smoothstep(0.02, 0.2, region);
    return smoothstep(from - SOFT_EDGE, from + SOFT_EDGE, ragged) * smoothstep(0.0, 0.45, region);
}

/// The colour of the photographs of skins like the character's.
float3 photographed(float2 uv) {
    const float2 inTile = clamp(uv, 0.5 / TILE_TEXELS, 1.0 - 0.5 / TILE_TEXELS) / TILES;
    float3 light = float3(0.0);
    const uint blended = uint(SKIN_PAINT.details.w + 0.5);
    for (uint index = 0; index < blended; ++index) {
        const float3 tone = tonesTexture.SampleLevel(linearSampler, SKIN_PAINT.tones[index].xy + inTile, 0.0).rgb;
        light += log(max(tone, float3(1.0e-3))) * SKIN_PAINT.tones[index].z;
    }
    const float3 folded = (detailTexture.SampleLevel(linearSampler, uv, 0.0).rgb * 255.0 - 128.0) / 127.0;
    light += SKIN_PAINT.detailColour.rgb * dot(folded * abs(folded), SKIN_PAINT.details.xyz);
    return exp(light);
}

/// The place that the painted texture has at `canvas`.
SkinClouds skinClouds() {
    return SkinClouds(cloudsTexture, linearSampler);
}

SkinPlace placeAt(float2 canvas) {
    return placeOnCanvas(SKIN_PAINT, canvas, placesTexture.SampleLevel(linearSampler, canvas, 0.0).rgb);
}

/// How the pits, furrows and creases of the skin keep light from it, and what they let out is redder.
float3 shaded(float3 colour, SkinPlace at, float4 zones, float lip) {
    const float3 grain = grainTexture.SampleLevel(linearSampler, at.metres / GRAIN_METRES, grainLevel(at, 1.0)).rgb;
    const float3 dips = saturate((0.5 - grain) * 2.0);
    const float pit = dips.r * dips.r * zones.r * SKIN_PAINT.grain.z * (1.0 - lip);
    const float furrow = dips.g * (1.0 - zones.r) * SKIN_PAINT.grain.w * (1.0 - lip);
    const SkinLines lines = SkinLines(linesTexture, at.canvas, at.isHead ? HEAD_CREASES_REACH : CREASES_REACH);
    const float cavity = creaseCavity(SKIN_PAINT, lines, max(at.texel.x, at.texel.y));
    return colour * exp(-HOLLOW_ABSORBS * (pit + furrow + cavity));
}

/// The colour of the skin without its hair.
float3 bareSkin(SkinPlace at) {
    const float4 zones = zonesTexture.SampleLevel(linearSampler, at.canvas, 0.0);
    const float moist = finishTexture.SampleLevel(linearSampler, at.canvas, 0.0).b * 2.0;
    const float lip = saturate(moist - 1.0);
    const float3 edges = exp(-LID_ABSORBS * (at.isHead ? saturate(moist) * (1.0 - lip) : 0.0));
    const float3 photo = photographed(at.uv);
    const float3 skin = photo * wornLight(SKIN_PAINT, skinClouds(), at, zones, lip);
    const float brightness = max(dot(photo, float3(0.35, 0.5, 0.15)), 0.02);
    float3 coloured = skin * edges;
    if (lip > 0.0) {
        const float height = lipHeight(skinClouds(), at);
        const float3 lips = SKIN_PAINT.lips.rgb * (0.4 + 0.6 * brightness / 0.35) * (1.0 + 0.16 * (height - 0.5));
        const float rim = 4.0 * lip * (1.0 - lip);
        coloured = lerp(coloured, lips, lip * SKIN_PAINT.lips.a) * (1.0 + 0.05 * rim);
    }
    return shaded(coloured, at, zones, lip);
}

/// Skin of the colour `colour` with the hair that grows from it and, in alpha, how much of it is free of hair.
float4 withHair(float3 colour, SkinPlace at) {
    const float2 uv = at.uv;
    const float2 marks = marksTexture.SampleLevel(linearSampler, uv, 0.0).rg;
    const float4 regions = regionsTexture.SampleLevel(linearSampler, uv, 0.0);
    const float deep = smoothstep(0.1, 0.7, regions.r);
    const float scalp =
        grown(regions.r, marks.r, SKIN_PAINT.scalp.z) *
        (SKIN_PAINT.scalp.x * deep * deep + SKIN_PAINT.scalp.y * deep * marks.r);
    const float stubbly = lerp(SKIN_PAINT.beard.w, 1.0, grown(regions.g, marks.g, SKIN_PAINT.beard.z));
    const float beard = stubbly * smoothstep(0.0, 0.6, regions.g) * (SKIN_PAINT.beard.x + SKIN_PAINT.beard.y * marks.g);
    const float brow = regions.b * SKIN_PAINT.marks.x;
    const float behindEdge = smoothstep(0.0, SHADE_REACH, regions.r - SKIN_PAINT.scalp.z + (marks.r - 0.3) * 0.12);
    const float dark = saturate(1.0 - 1.4 * dot(SKIN_PAINT.hair.rgb, float3(0.30, 0.59, 0.11)));
    const float under = saturate(scalp) * SKIN_PAINT.scalp.w * behindEdge * behindEdge * dark;
    const float3 shaded =
        colour * pow(min(SKIN_PAINT.hair.rgb * SHADE_AMONG_ROOTS / max(colour, float3(1.0e-3)), float3(1.0)), under);
    const float lashes = marks.g * regions.a * SKIN_PAINT.marks.y;
    const float cover = 1.0 - (1.0 - saturate(scalp)) * (1.0 - saturate(beard)) * (1.0 - saturate(brow));
    const float3 hairy = lerp(shaded, min(SKIN_PAINT.hair.rgb, shaded), cover);
    return float4(lerp(hairy, min(SKIN_PAINT.hair.rgb * LASHES_DARKER, hairy), lashes), 1.0 - cover);
}
