/// \file
/// What the maps of a character's skin mean: its colour, its relief and how rough it is, for drawing it and for laying
/// it out in textures of its own.

#pragma once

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

/// The same as `STEEPEST` in `training/creator_export/anatomy.py`, for the largest slope `definitionTexture` holds.
static const float STEEPEST_MUSCLE = 0.75;
/// The same as `REACH` and `WIDEST` in `training/creator_export/veins.py`, in metres.
static const float VEIN_REACH = 0.008;
static const float WIDEST_VEIN = 0.004;
/// How far below the heart veins are as full as they get, in metres, how much fuller than its threshold a vein has to
/// be to stand out fully, and how high it stands out then, as a share of its width.
static const float VEINS_FULL_BELOW = 0.6;
static const float VEIN_RISES = 0.35;
static const float VEIN_HEIGHT = 0.26;
static const float3 VEIN_TINT = float3(0.80, 0.93, 1.0);
/// How much the brightness changes from texel to texel, as a share of it, where skin is dyed and not uneven.
static const float DYED_CHANGE = 0.30;

/// How full the veins are at `height` in the world.
float veinFullness(SkinMaterial material, float height) {
    return material.veins.x + material.veins.y * clamp((material.veins.z - height) / VEINS_FULL_BELOW, -1.0, 1.0);
}

/// The closest vein at a place on the skin.
struct SkinVein {
    /// How much the place lies over it, from 0 to 1.
    float over;
    float2 slope;
};

/// What `drawn`, a texel of the map of the veins, says where they are as full as `fullness`.
SkinVein skinVein(float4 drawn, float fullness) {
    const float filled = saturate((fullness - drawn.a) / VEIN_RISES);
    const float2 toVein = (drawn.rg * (255.0 / 254.0) * 2.0 - 1.0) * VEIN_REACH;
    const float width = max(drawn.b * WIDEST_VEIN * (1.0 + 0.6 * filled), 1.0e-4);
    SkinVein vein;
    vein.over = filled * exp(-dot(toVein, toVein) / (width * width));
    vein.slope = toVein * (2.0 * VEIN_HEIGHT * vein.over / width);
    return vein;
}

/// How steep the skin is over muscles that show as much as `defined` tells, from the map of their slopes.
float2 skinMuscleSlope(float2 muscles, float defined) {
    return (muscles * 255.0 - 128.0) * (STEEPEST_MUSCLE / 127.0 * defined);
}

/// How much of a lip there is, from the map of the skin's marks.
float skinLip(float4 marks) {
    return saturate(marks.b * 2.0 - 1.0);
}

float skinBrightness(float3 painted) {
    return max(dot(painted, float3(0.35, 0.5, 0.15)), 0.02);
}

/// How steep skin is whose painted colour has the brightness `here`, and `next` one texel on in each direction: what is
/// brighter stands out, but the edges of ink do not.
float2 skinPaintedSlope(float here, float2 next) {
    const float2 change = (next - here) * (2.0 / here);
    const float2 dyed = change / DYED_CHANGE;
    return change / (1.0 + dyed * dyed);
}

/// The colour of skin that is `painted`: `lip` as `skinLip` tells, flushed by `blush`, with pores that let `poreLight`
/// out and show by `poreAmount`, `overVein` as in `SkinVein`.
float3 skinAlbedo(
    SkinMaterial material,
    float3 painted,
    float lip,
    float blush,
    float poreLight,
    float poreAmount,
    float overVein) {
    float3 albedo = painted * material.pigment.rgb;
    albedo = lerp(albedo, albedo * float3(1.10, 0.70, 0.68), saturate(blush * material.relief.w));
    albedo = lerp(albedo, material.lips.rgb * (0.4 + 0.6 * skinBrightness(painted) / 0.35), lip * material.lips.a);
    albedo *= lerp(1.0, 0.72 + 0.28 * poreLight, saturate(poreAmount));
    return albedo * lerp(float3(1.0), VEIN_TINT, overVein * material.veins.w);
}

/// How rough skin is that the map of its marks calls `matt`, where it sees the share `occlusion` of its surroundings.
float skinRoughness(SkinMaterial material, float matt, float lip, float occlusion) {
    return clamp(
        material.surface.x + matt * material.surface.y - lip * 0.10 + (1.0 - occlusion) * 0.10, 0.18, 0.95);
}
