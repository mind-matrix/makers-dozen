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
/// How far towards the nose the pink corner of an eye begins and is whole, as angles about the eye's centre.
static const float2 PINK_CORNER = float2(0.48, 0.68);
/// How much faster than the angle to the side the edges of the lids come together.
static const float LIDS_CURVE = 1.2;
/// How high the tears stand along the lower lid, as an angle about the eye's centre.
static const float TEARS = 0.045;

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
    const float2 round = float2(angle * 17.0 + bend * 20.0, outwards * 2.6 + seed * 5.0);
    const float hollows = smoothstep(0.60, 0.78, creatorNoise(round, 17.0)) *
                          smoothstep(0.12, 0.30, outwards) * smoothstep(0.85, 0.60, outwards);
    const float collar = exp(-pow((outwards - 0.24 - (broad - 0.5) * 0.12) / 0.10, 2.0));
    const float3 base = lerp(float3(dot(material.iris.rgb, float3(0.30, 0.59, 0.11))), material.iris.rgb, 0.82);
    float3 colour = base * (0.30 + 1.90 * fibres * fibres) * (1.0 - 0.45 * hollows);
    colour = lerp(colour, base * float3(1.50, 1.05, 0.62) * (0.45 + fibres), collar * 0.55);
    colour *= lerp(1.0, 0.20, smoothstep(0.58, 1.02, radius));
    colour *= smoothstep(0.0, 0.10, outwards) * 0.8 + 0.2;
    return lerp(float3(0.004), colour, smoothstep(pupil - 0.035, pupil + 0.035, radius));
}

/// The colour of an eye at `place`, from the middle of its pupil in units of its radius: `iris` within, and around it
/// a white that is redder the further to the side it lies, which `inwards` tells as an angle towards the nose, where it
/// ends in a pink corner.
float3 eyeAlbedo(EyeMaterial material, float2 place, float inwards, float3 iris) {
    const float across = length(place);
    const float angle = atan2(place.y, place.x);
    const float corner = saturate((abs(inwards) - 0.30) * 1.6);
    const float veinNoise = creatorNoise(float2(angle * 9.0 + 40.0 + creatorNoise(place * 14.0 + 9.0, 512.0) * 1.8,
                                                across * 5.0 + material.lids.w), 512.0);
    const float fineNoise = creatorNoise(float2(angle * 21.0 + creatorNoise(place * 23.0 + 3.0, 512.0) * 2.4,
                                                across * 9.0 + material.lids.w * 3.0), 512.0);
    const float veins = max(smoothstep(0.050, 0.0, abs(veinNoise - 0.5)),
                            0.55 * smoothstep(0.060, 0.0, abs(fineNoise - 0.5))) * smoothstep(0.54, 0.92, across);
    float3 white = lerp(float3(0.60, 0.555, 0.51), float3(0.56, 0.37, 0.31), corner * 0.85);
    white = lerp(white, white * float3(1.0, 0.88, 0.66), material.lids.z * 0.7);
    white = lerp(white, float3(0.55, 0.15, 0.12), veins * (0.16 + 0.26 * corner + 0.12 * material.lids.z));
    white = lerp(white, float3(0.52, 0.20, 0.17), smoothstep(PINK_CORNER.x, PINK_CORNER.y, inwards));
    return lerp(iris, white, smoothstep(IRIS_RADIUS * 0.86, IRIS_RADIUS * 1.14, across));
}

/// What the lids keep from an eye.
struct EyeShade {
    /// How far below the edge of the upper lid the place is, as an angle.
    float upper;
    /// The share of its surroundings the place sees.
    float occlusion;
    /// How much the tears that stand along the lower lid turn the surface upwards.
    float tears;
};

/// How the lids shade the place at the angles `facing`, up and sideways, about the eye's centre in the head's space.
EyeShade eyeShade(EyeMaterial material, float2 facing) {
    EyeShade shade;
    shade.upper = material.lids.x * cos(facing.y * LIDS_CURVE) - facing.x;
    const float lower = facing.x - material.lids.y * cos(facing.y * LIDS_CURVE);
    shade.tears = exp(-pow((lower - 0.5 * TEARS) / TEARS, 2.0));
    shade.occlusion = (0.22 + 0.78 * smoothstep(-0.02, 0.34, shade.upper)) *
                      (0.60 + 0.40 * smoothstep(-0.02, 0.16, lower)) *
                      (1.0 - 0.45 * saturate(abs(facing.y) - 0.45));
    return shade;
}
