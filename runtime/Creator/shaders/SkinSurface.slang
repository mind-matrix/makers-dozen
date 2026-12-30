/// \file
/// What the maps of a character's skin mean: its colour, its relief and how rough it is, for drawing it and for laying
/// it out in textures of its own.

#pragma once

struct SkinMaterial {
    /// rgb: what the painted colour is multiplied by. a: how much light passes through thin parts.
    float4 pigment;
    /// xy: how steep the pits, or on the body the crinkles, and the furrows of the skin's grain are. z: how many times
    /// its tiles repeat across the texture of the body. w: how clearly the muscles show.
    float4 relief;
    /// x: how strongly the skin mirrors light, 1 being skin's own. y: how much of the scattering is applied.
    float4 surface;
    /// x: how full the veins are level with the heart. y: how much fuller they are far below it. z: the height of the
    /// heart in the world. w: how strongly they tint the skin.
    float4 veins;
};

/// The largest slope that the texture of the skin's relief holds.
static const float STEEPEST_SKIN = 1.25;
/// The same as `STEEPEST` in `training/creator_export/anatomy.py`, for the largest slope `definitionTexture` holds.
static const float STEEPEST_MUSCLE = 0.75;
/// The largest slope that the texture of the veins holds.
static const float STEEPEST_VEIN = 0.35;
/// How far below the heart veins are as full as they get, in metres, and how much fuller than its threshold a vein has
/// to be to stand out fully. Until it is as full as the first of `VEIN_LIFTS` it only shows through the skin.
static const float VEINS_FULL_BELOW = 0.6;
static const float VEIN_RISES = 0.35;
static const float2 VEIN_LIFTS = float2(0.12, 0.95);
static const float VEIN_SHOWS = 0.45;
static const float3 VEIN_TINT = float3(0.68, 0.86, 0.99);
/// How much rougher skin is where it sees nothing of its surroundings.
static const float HIDDEN_ROUGHER = 0.10;

/// How full the veins are at `height` in the world.
float veinFullness(SkinMaterial material, float height) {
    return material.veins.x + material.veins.y * clamp((material.veins.z - height) / VEINS_FULL_BELOW, -1.0, 1.0);
}

/// The veins at a place on the skin.
struct SkinVein {
    /// How much of their colour shows, from 0 to 1.
    float over;
    float2 slope;
};

/// What `drawn`, a texel that `VeinCanvas.slang` paints, says where the veins are as full as `fullness`.
SkinVein skinVein(float4 drawn, float fullness) {
    const float filled = saturate((fullness + 1.0 - 2.0 * drawn.a) / VEIN_RISES);
    SkinVein vein;
    vein.over = drawn.b * smoothstep(0.0, VEIN_SHOWS, filled);
    vein.slope = (drawn.rg * 255.0 - 128.0) * (STEEPEST_VEIN / 127.0 * smoothstep(VEIN_LIFTS.x, VEIN_LIFTS.y, filled));
    return vein;
}

/// How steep the skin is over muscles that show as much as `defined` tells, from the map of their slopes.
float2 skinMuscleSlope(float2 muscles, float defined) {
    return (muscles * 255.0 - 128.0) * (STEEPEST_MUSCLE / 127.0 * defined);
}

/// How steep the folds of the skin are, from `relief`, a texel of the texture `SkinRelief.slang` paints.
float2 skinFolds(float4 relief) {
    return (relief.rg * 255.0 - 128.0) * (STEEPEST_SKIN / 127.0);
}

/// How steep the grain of the skin is there, from `grain`, a texel of the tile of its slopes: pits, or on the body
/// crinkles (rg), or furrows (ba).
float2 skinGrain(SkinMaterial material, float4 relief, float4 grain) {
    const float which = relief.b * 2.0 - 1.0;
    return (grain.rg * 255.0 - 128.0) * (max(which, 0.0) * material.relief.x / 127.0) +
           (grain.ba * 255.0 - 128.0) * (max(-which, 0.0) * material.relief.y / 127.0);
}

/// The colour of skin that is `painted` over a vein that shows `overVein`.
float3 skinAlbedo(SkinMaterial material, float3 painted, float overVein) {
    return painted * material.pigment.rgb * lerp(float3(1.0), VEIN_TINT, overVein * material.veins.w);
}

/// How rough skin is that sees the share `occlusion` of its surroundings.
float skinRoughness(float4 relief, float occlusion) {
    return clamp(relief.a + (1.0 - occlusion) * HIDDEN_ROUGHER, 0.18, 0.95);
}
