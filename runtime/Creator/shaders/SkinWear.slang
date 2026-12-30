/// \file
/// What blood, sun and the years do to skin, and what a character's skin is painted from.

#pragma once

#include "SkinLines.slang"
#include "SkinWindow.slang"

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
    float4 canvas;
    float4 lips;
    float4 blood;
    float4 pigment;
    float4 spots;
    float4 folds;
    float4 grain;
    float4 finish;
    float4 veins;
    /// Two creases each: how wide and how deep they are, in metres.
    float4 creases[MOST_LINES / 2];
};

/// The width of the tiles of `skin_grain.jpg` on the skin, in metres, and their size in texels.
static const float GRAIN_METRES = 0.031;
static const float GRAIN_TEXELS = 512.0;
/// As in `training/creator_export/skin_grain.py`.
static const float CLOUD_BUMPS = 16.0;
/// The same as `REACH` in `training/creator_export/creases.py`, in metres.
static const float CREASES_REACH = 0.006;
static const float HEAD_CREASES_REACH = 0.003;
/// What the hollows of the skin take from light of each colour.
static const float3 HOLLOW_ABSORBS = float3(0.62, 1.00, 1.12);
/// What pigment, and what blood takes from it.
static const float3 PIGMENT_ABSORBS = float3(0.62, 1.00, 1.42);
static const float3 BLOOD_ABSORBS = float3(-0.06, 0.62, 0.56);

/// A place on the skin.
struct SkinPlace {
    /// Where the texture of the body has it.
    float2 uv;
    /// Where the texture that is painted has it.
    float2 canvas;
    /// How far it is from the corner of the body's texture on the skin, which has the same scale on all of the body,
    /// and on all of the head.
    float2 metres;
    /// How much larger than that scale the skin is there.
    float larger;
    /// How large a texel of the painted texture is there, in metres.
    float2 texel;
    /// How far it is from where the texture is cut, in metres.
    float room;
    /// How far crinkles run along the rows of the texture.
    float rows;
    bool isHead;
    /// Whether there is any skin, and not a part of the texture that shows none.
    bool isSkin;
};

/// Where the texture painted after `paint` has the place that the body's texture has at `uv`.
float2 canvasFromSkin(SkinPaint paint, float2 uv) {
    return paint.canvas.x > 0.5 ? headFromSkin(uv) : uv;
}

/// The place that the texture painted after `paint` has at `canvas`, where `places` is a texel of `skin_places.png` or
/// `face_places.png`.
SkinPlace placeOnCanvas(SkinPaint paint, float2 canvas, float3 places) {
    SkinPlace at;
    at.isHead = paint.canvas.x > 0.5;
    at.canvas = canvas;
    at.uv = at.isHead ? skinFromHead(canvas) : canvas;
    const float usual = at.isHead ? HEAD_METRES : BODY_METRES;
    const float metres = metresAt(places);
    at.metres = at.uv * usual;
    at.larger = metres / usual;
    at.texel = (at.isHead ? headSpan(canvas) : float2(1.0)) * (metres * paint.canvas.y);
    at.room = places.g * CUT_ROOM;
    at.rows = places.b;
    at.isSkin = places.r > 0.0;
    return at;
}

/// Which mip level of the grain a texel of the painted texture covers, where its tiles are `scale` times as large.
float grainLevel(SkinPlace at, float scale) {
    return max(log2(max(at.texel.x, at.texel.y) / (GRAIN_METRES * scale * at.larger / GRAIN_TEXELS)), 0.0);
}

/// Four numbers from 0 to 1 that seem random but are the same for the same `cell`.
float4 skinRandoms(float2 cell) {
    const float4 mixed = frac(cell.xyxy * float4(0.1031, 0.1030, 0.0973, 0.1099));
    const float4 more = mixed + dot(mixed, mixed.wzxy + 33.33);
    return frac((more.xxyz + more.yzzw) * more.zywx);
}

/// The tile of `skin_clouds.png`.
struct SkinClouds {
    Texture2D tile;
    SamplerState smooth;

    /// Smooth noise from 0 to 1 whose bumps are 1 apart.
    float bumps(float2 at) {
        return tile.SampleLevel(smooth, at / (2.0 * CLOUD_BUMPS), 0.0).g;
    }

    /// Clouds from -1 to 1, the largest 1 apart.
    float drifting(float2 at) {
        return tile.SampleLevel(smooth, at / CLOUD_BUMPS, 0.0).r * 2.0 - 1.0;
    }
};

/// Spots strewn over the skin, no two characters having them in the same places.
struct Spots {
    /// At most one lies in each square of this side, in metres.
    float every;
    /// The least and the greatest distance from their middle to their edge, in metres.
    float2 reach;
    /// How much of that their edge takes.
    float soft;
    /// Sets those of one kind apart from those of others.
    float kind;

    /// How much of the place `at` one covers where `share` of such squares have one, for the character `person`. The
    /// middle of each lies well inside its square and none reaches beyond the next, so only the four squares closest to
    /// the place can have one that does.
    float over(SkinClouds clouds, SkinPlace at, float share, float person) {
        if (share <= 0.0) {
            return 0.0;
        }
        const float2 metres = at.metres;
        const float2 square = metres / every;
        const float strewn = share * at.larger * at.larger;
        const float2 cell = floor(square - 0.5);
        const float2 own = float2(kind * 57.0 + person * 911.0, kind * 23.0 + person * 577.0);
        const float ragged = 1.0 + 0.30 * clouds.drifting(metres / reach.y * 1.3 + kind * 17.0);
        float covered = 0.0;
        for (int index = 0; index < 4; ++index) {
            const float2 other = cell + float2(index & 1, index >> 1);
            const float4 chances = skinRandoms(other + own);
            const float edge = lerp(reach.x, reach.y, chances.z * chances.z) * ragged;
            const float away = length(square - other - 0.2 - 0.6 * chances.xy) * every * at.larger;
            const float dark = chances.w < strewn ? 0.30 + 0.70 * chances.w / strewn : 0.0;
            covered = max(covered, dark * (1.0 - smoothstep(edge * (1.0 - soft), edge, away)));
        }
        return covered * smoothstep(0.0, reach.y, at.room);
    }
};

static const Spots FRECKLES = {0.0034, float2(0.0004, 0.0013), 1.00, 1.0};
static const Spots SUN_SPOTS = {0.0150, float2(0.0014, 0.0050), 0.40, 2.0};
static const Spots SMALL_SUN_SPOTS = {0.0065, float2(0.0006, 0.0017), 0.55, 3.0};
static const Spots CHERRY_SPOTS = {0.0600, float2(0.0008, 0.0018), 0.50, 4.0};
static const Spots PALE_SPOTS = {0.0150, float2(0.0010, 0.0024), 0.45, 5.0};
static const Spots BRUISES = {0.0900, float2(0.0070, 0.0190), 0.85, 6.0};

/// How much of its colour the skin at a place sends back, for all that has changed it. `zones` are those of
/// `training/creator_export/skin_zones.py`, `lip` how much of a lip it is.
float3 wornLight(SkinPaint paint, SkinClouds clouds, SkinPlace at, float4 zones, float lip) {
    const float person = paint.canvas.z;
    const float sun = zones.a;
    const float calm = smoothstep(0.0, 0.02, at.room);
    const float2 moved = at.metres + person * float2(3.1, 1.7);
    const float wide = calm * clouds.drifting(moved / 0.034);
    const float close = calm * clouds.drifting(moved / 0.0075 + 11.0);
    const float limb = at.isHead ? 0.0 : smoothstep(0.25, 0.55, sun);
    float pigment = paint.pigment.x * sun + paint.pigment.y * (0.35 + 0.65 * sun) * (0.6 * wide + 0.4 * close);
    pigment += 0.52 * FRECKLES.over(clouds, at, paint.spots.x + paint.spots.y * smoothstep(0.55, 0.95, sun), person);
    pigment += 0.50 * SUN_SPOTS.over(clouds, at, paint.spots.z * sun, person);
    pigment += 0.36 * SMALL_SUN_SPOTS.over(clouds, at, paint.spots.z * 1.5 * sun, person);
    pigment -= 0.34 * PALE_SPOTS.over(clouds, at, paint.pigment.z * limb, person);
    float blood = paint.blood.x * (zones.b - 0.5) + paint.blood.y * (0.35 * wide + 0.65 * close) * (0.5 + zones.b);
    if (at.isHead) {
        const float2 winding = moved / 0.0017 + 1.6 * float2(clouds.bumps(moved / 0.0031), close);
        const float vessels = 1.0 - abs(2.0 * clouds.bumps(winding) - 1.0);
        blood += paint.blood.z * smoothstep(0.62, 0.80, zones.b) * smoothstep(0.86, 0.97, vessels);
    }
    const float3 worn =
        exp(-PIGMENT_ABSORBS * pigment - BLOOD_ABSORBS * blood) * lerp(float3(1.0), paint.finish.rgb, 1.0 - lip);
    const float trunk = at.isHead ? 0.0 : 1.0 - smoothstep(0.30, 0.55, sun);
    const float cherry = CHERRY_SPOTS.over(clouds, at, paint.spots.w * trunk, person);
    const float bruised = paint.pigment.w * smoothstep(0.60, 0.85, sun) * (at.isHead ? 0.0 : 1.0);
    const float bruise = BRUISES.over(clouds, at, bruised, person);
    return lerp(float3(1.0), worn, 1.0 - 0.8 * lip) *
           lerp(float3(1.0), float3(0.62, 0.10, 0.12), saturate(cherry * 1.4)) *
           lerp(float3(1.0), float3(0.74, 0.50, 0.60), bruise);
}

/// The height of the lines across the lips, from 0 to 1.
float lipHeight(SkinClouds clouds, SkinPlace at) {
    const float2 across = float2(at.metres.y, at.metres.x);
    const float sway = clouds.bumps(across / float2(0.0040, 0.0055)) * 0.9;
    const float coarse = clouds.bumps(float2(across.x / 0.00125 + sway, across.y / 0.011));
    const float fine = clouds.bumps(float2(across.x / 0.00055 + sway * 2.0, across.y / 0.006 + 5.0));
    return 1.0 - pow(1.0 - (0.68 * coarse + 0.32 * fine), 1.6);
}

/// What a crease does to the skin at a place.
struct Creased {
    /// How steeply the skin rises along the tangent and the bitangent.
    float2 slope;
    /// How deep in it the place lies, over its depth.
    float inside;
    float depth;
};

/// The widths of the cushions beside a crease and how far from its middle they are highest, in widths of the crease,
/// and how high they are, over its depth.
static const float CUSHION_WIDTH = 1.7;
static const float CUSHION_AT = 2.3;
static const float CUSHION_HEIGHT = 0.24;

/// The narrowest crease that a texture shows without breaking it up, over the size of its texels.
static const float NARROWEST_CREASE = 0.8;

/// What the crease `line` does in a texture whose texels are `texel` large, in metres.
Creased creased(SkinPaint paint, SkinLine line, float texel) {
    const float4 pair = paint.creases[line.number / 2];
    const float2 look = line.number % 2 == 0 ? pair.xy : pair.zw;
    const float own = max(look.x * lerp(0.55, 1.0, line.strength), 1.0e-5);
    const float width = max(own, NARROWEST_CREASE * texel);
    const float away = max(length(line.way), 1.0e-7);
    const float over = away / width;
    const float beside = (over - CUSHION_AT) / CUSHION_WIDTH;
    const float cushion = CUSHION_HEIGHT * exp(-beside * beside);
    Creased crease;
    crease.depth = look.y * line.strength * own / width;
    crease.inside = 1.0 / (1.0 + 1.6 * over * over + over * over * over * over);
    const float steep = crease.inside * crease.inside * (3.2 * over + 4.0 * over * over * over) -
                        2.0 * beside / CUSHION_WIDTH * cushion;
    crease.slope = line.way * (-crease.depth * steep / (width * away));
    return crease;
}

/// The deepest crease of `lines` in a texture whose texels are `texel` large, in metres.
Creased deepestCrease(SkinPaint paint, SkinLines lines, float texel) {
    Creased deepest;
    deepest.slope = float2(0.0);
    deepest.inside = 0.0;
    deepest.depth = 0.0;
    for (int index = 0; index < 4; ++index) {
        if (lines.found[index].number > 0) {
            const Creased crease = creased(paint, lines.found[index], texel);
            if (abs(crease.depth) * crease.inside > abs(deepest.depth) * deepest.inside) {
                deepest = crease;
            }
        }
    }
    return deepest;
}

/// How much light a depth of a metre keeps from a crease.
static const float DEPTH_SHADES = 620.0;

/// How much `lines` keep light from the skin in a texture whose texels are `texel` large, in metres.
float creaseCavity(SkinPaint paint, SkinLines lines, float texel) {
    const Creased crease = deepestCrease(paint, lines, texel);
    return clamp(crease.depth * DEPTH_SHADES, -0.12, 0.9) * crease.inside;
}
