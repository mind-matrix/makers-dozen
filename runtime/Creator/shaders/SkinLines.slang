/// \file
/// Reads the lines on the skin that `training/creator_export/skin_lines.py` draws: veins and creases.

#pragma once

static const uint MOST_LINES = 256;

/// The closest line to a place on the skin.
struct SkinLine {
    /// The way to its middle along the tangent and the bitangent, in metres.
    float2 way;
    /// Its number, 0 for none.
    uint number;
    /// How strong it is here, from 0 to 1.
    float strength;
};

/// The lines around the place `uv` of `drawn`, which holds the way to them over `reach` metres. There are up to four.
/// Between texels that hold one line the way to it changes evenly, and the ways to two are never mixed.
struct SkinLines {
    SkinLine found[4];

    __init(Texture2D drawn, float2 uv, float reach) {
        uint width;
        uint height;
        drawn.GetDimensions(width, height);
        const float2 size = float2(width, height);
        const float2 place = uv * size - 0.5;
        const float2 corner = floor(place);
        const float2 between = place - corner;
        float4 texels[4];
        float shares[4];
        for (int index = 0; index < 4; ++index) {
            const int2 next = int2(index & 1, index >> 1);
            const int2 texel = clamp(int2(corner) + next, int2(0), int2(size) - 1);
            texels[index] = drawn.Load(int3(texel, 0));
            shares[index] =
                (next.x == 1 ? between.x : 1.0 - between.x) * (next.y == 1 ? between.y : 1.0 - between.y);
        }
        for (int index = 0; index < 4; ++index) {
            const uint number = uint(texels[index].b * 255.0 + 0.5);
            found[index].number = number;
            found[index].way = float2(0.0);
            found[index].strength = 0.0;
            if (number > 0) {
                float3 sum = float3(0.0);
                float share = 0.0;
                for (int other = 0; other < 4; ++other) {
                    if (uint(texels[other].b * 255.0 + 0.5) == number) {
                        sum += texels[other].rga * shares[other];
                        share += shares[other];
                    }
                }
                sum /= max(share, 1.0e-4);
                found[index].way = (sum.xy * (255.0 / 254.0) * 2.0 - 1.0) * reach;
                found[index].strength = sum.z * smoothstep(0.0, 0.35, share);
            }
        }
    }
};
