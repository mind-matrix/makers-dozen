/// \file
/// What the maps of a garment mean: its colour and its relief, for drawing it and for laying it out in textures of its
/// own.

#pragma once

struct ClothMaterial {
    /// x: roughness. y: how bright the fibres are at grazing angles. z: how many tiles of the weave the texture is wide.
    /// w: how deep the weave is.
    float4 weave;
    /// x: reflectance at normal incidence. y: how much of all light is kept from it, from 0 to 1. z: strength of the
    /// normal texture. w: how pale undyed threads are.
    float4 finish;
    /// xyz: what its colours are multiplied by. w: how much the blue of the normal texture adds to the roughness, and
    /// how much of its alpha is metal.
    float4 tint;
};

/// How steep the weave is where it is deepest.
static const float WEAVE_SLOPE = 1.6;
static const float3 UNDYED = float3(0.62, 0.64, 0.66);
static const float PRINT_ROUGHNESS = 0.6;
/// How much of the weave shows through what is printed on it.
static const float WEAVE_IN_PRINT = 0.45;

/// How much of the weave shows where `bare` of the cloth has no print.
float weaveShown(float bare) {
    return lerp(WEAVE_IN_PRINT, 1.0, bare);
}

/// How steep the cloth rises along the tangent and against the bitangent, from texels of its normal texture and of its
/// weave, where `bare` of it has no print.
float2 clothSlope(ClothMaterial material, float2 folds, float4 threads, float bare) {
    return (folds * 2.0 - 1.0) * material.finish.z +
           (threads.xy * 2.0 - 1.0) * (WEAVE_SLOPE * material.weave.w * weaveShown(bare));
}

/// The colour of cloth that is `painted`, with how much of it has no print in alpha.
float3 clothAlbedo(ClothMaterial material, float4 painted, float4 threads) {
    return material.tint.rgb *
           lerp(painted.rgb, UNDYED, (1.0 - threads.a) * material.finish.w * painted.a) *
           lerp(1.0, threads.b, material.weave.w * weaveShown(painted.a));
}

/// How rough cloth is and how much of it is metal, where the normal texture reads `detail` and none of the weave is
/// painted over for `bare` 1.
float2 clothFinish(ClothMaterial material, float4 detail, float bare) {
    return float2(
        saturate(lerp(min(material.weave.x, PRINT_ROUGHNESS), material.weave.x, bare) + detail.z * material.tint.w),
        detail.w * material.tint.w);
}
