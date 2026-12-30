/// \file
/// Noise that varies the ground of a showroom from place to place.

#pragma once

float floorHash(float2 at) {
    const float3 p = frac(float3(at.xyx) * 0.1031);
    const float3 q = p + dot(p, p.yzx + 33.33);
    return frac((q.x + q.y) * q.z);
}

float floorNoise(float2 at) {
    const float2 cell = floor(at);
    const float2 part = at - cell;
    const float2 blend = part * part * (3.0 - 2.0 * part);
    return lerp(
        lerp(floorHash(cell), floorHash(cell + float2(1.0, 0.0)), blend.x),
        lerp(floorHash(cell + float2(0.0, 1.0)), floorHash(cell + float2(1.0, 1.0)), blend.x),
        blend.y);
}
