/// \file
/// What a human eye looks like all over, for drawing it and for laying it out in a texture of its own.

#pragma once

#include "CreatorNoise.slang"

struct EyeMaterial {
    /// rgb: the iris's colour. a: the pupil's radius as a share of the iris's.
    float4 iris;
    /// x: how high the upper lid's edge is, as an angle about the eye's centre. y: the lower lid's. z: how much older
    /// the white looks, from 0 to 1. w: a number that differs between eyes.
    float4 lids;
};

static const float IRIS_RADIUS = 0.485;

/// The iris's colour at `at`, in units of its radius.
float3 irisColour(EyeMaterial material, float2 at) {
    const float seed = material.lids.w;
    const float radius = length(at);
    const float angle = atan2(at.y, at.x) / (2.0 * 3.14159265) + 0.5;
    const float pupil = material.iris.a;
    const float outwards = saturate((radius - pupil) / (1.0 - pupil));
    const float bend = (creatorNoise(float2(angle * 14.0, outwards * 2.0 + seed), 14.0) - 0.5) * 0.035;
    const float fine = creatorNoise(float2((angle + bend) * 130.0, outwards * 3.0 + seed), 130.0);
    const float coarse = creatorNoise(float2((angle + bend) * 46.0, outwards * 2.2 + seed * 3.0), 46.0);
    const float broad = creatorNoise(float2(angle * 9.0, outwards * 1.6 + seed * 7.0), 9.0);
    const float fibres = fine * 0.45 + coarse * 0.40 + broad * 0.15;
    const float collar = exp(-pow((outwards - 0.24 - (broad - 0.5) * 0.12) / 0.10, 2.0));
    const float3 base = material.iris.rgb;
    float3 colour = base * (0.42 + 1.35 * fibres * fibres * 1.6);
    colour = lerp(colour, base * float3(1.55, 1.12, 0.62) * (0.5 + fibres), collar * 0.55);
    colour *= lerp(1.0, 0.16, smoothstep(0.66, 0.98, radius));
    colour *= smoothstep(0.0, 0.10, outwards) * 0.8 + 0.2;
    return lerp(float3(0.004), colour, smoothstep(pupil - 0.035, pupil + 0.035, radius));
}

/// The colour of an eye at `place`, from the middle of its pupil in units of its radius: `iris` within, and around it
/// a white that is redder the further to the side it lies, which `sideways` tells as an angle.
float3 eyeAlbedo(EyeMaterial material, float2 place, float sideways, float3 iris) {
    const float across = length(place);
    const float angle = atan2(place.y, place.x);
    const float corner = saturate((abs(sideways) - 0.30) * 1.6);
    const float veinNoise = creatorNoise(float2(angle * 9.0 + 40.0 + creatorNoise(place * 14.0 + 9.0, 512.0) * 1.8,
                                                across * 5.0 + material.lids.w), 512.0);
    const float veins = smoothstep(0.045, 0.0, abs(veinNoise - 0.5)) * smoothstep(0.56, 0.95, across);
    float3 white = lerp(float3(0.72, 0.69, 0.655), float3(0.68, 0.52, 0.46), corner * 0.75);
    white = lerp(white, white * float3(1.0, 0.88, 0.66), material.lids.z * 0.7);
    white = lerp(white, float3(0.62, 0.20, 0.16), veins * (0.10 + 0.16 * corner + 0.10 * material.lids.z));
    return lerp(iris, white, smoothstep(IRIS_RADIUS * 0.90, IRIS_RADIUS * 1.12, across));
}

/// What the lids keep from an eye.
struct EyeShade {
    /// How far below the edge of the upper lid the place is, as an angle.
    float upper;
    /// The share of its surroundings the place sees.
    float occlusion;
};

/// How the lids shade the place at the angles `facing`, up and sideways, about the eye's centre in the head's space.
EyeShade eyeShade(EyeMaterial material, float2 facing) {
    EyeShade shade;
    shade.upper = material.lids.x * cos(facing.y * 0.9) - facing.x;
    const float lower = facing.x - material.lids.y * cos(facing.y * 0.9);
    shade.occlusion = (0.30 + 0.70 * smoothstep(-0.02, 0.30, shade.upper)) *
                      (0.55 + 0.45 * smoothstep(-0.02, 0.16, lower)) *
                      (1.0 - 0.45 * saturate(abs(facing.y) - 0.45));
    return shade;
}
