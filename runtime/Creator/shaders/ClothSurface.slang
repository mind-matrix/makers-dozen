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
};

/// How steep the weave is where it is deepest.
static const float WEAVE_SLOPE = 1.6;
static const float3 UNDYED = float3(0.62, 0.64, 0.66);
static const float PRINT_ROUGHNESS = 0.6;

/// How steep the cloth rises along the tangent and against the bitangent, from texels of its normal texture and of its
/// weave, of which `shows` is seen.
float2 clothSlope(ClothMaterial material, float2 folds, float4 threads, float shows) {
    return (folds * 2.0 - 1.0) * material.finish.z +
           (threads.xy * 2.0 - 1.0) * (WEAVE_SLOPE * material.weave.w * shows);
}

/// The colour of cloth that is `painted`, with how much of its weave shows in alpha.
float3 clothAlbedo(ClothMaterial material, float4 painted, float4 threads) {
    return lerp(painted.rgb, UNDYED, (1.0 - threads.a) * material.finish.w * painted.a) *
           lerp(1.0, threads.b, material.weave.w * painted.a);
}
