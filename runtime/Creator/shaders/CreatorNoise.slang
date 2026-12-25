/// \file
/// Numbers that look random and are always the same for a place.

#pragma once

float creatorHash(float2 at) {
    const float3 p = frac(float3(at.xyx) * 0.1031);
    const float3 q = p + dot(p, p.yzx + 33.33);
    return frac((q.x + q.y) * q.z);
}

/// Smooth noise of one lattice cell per unit, from 0 to 1. `period` repeats it along x.
float creatorNoise(float2 at, float period) {
    const float2 cell = floor(at);
    const float2 part = at - cell;
    const float2 blend = part * part * (3.0 - 2.0 * part);
    const float left = cell.x - period * floor(cell.x / period);
    const float right = left + 1.0 >= period ? 0.0 : left + 1.0;
    return lerp(
        lerp(creatorHash(float2(left, cell.y)), creatorHash(float2(right, cell.y)), blend.x),
        lerp(creatorHash(float2(left, cell.y + 1.0)), creatorHash(float2(right, cell.y + 1.0)), blend.x),
        blend.y);
}
