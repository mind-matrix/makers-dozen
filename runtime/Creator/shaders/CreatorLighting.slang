/// \file
/// Lighting the creator's material shaders share: a soft shadow, a microfacet highlight, occlusion of mirrored light,
/// and small noises.
///
/// Compiled with `CREATOR_LEAN`, shaders leave out what shows least, for devices like the Raspberry Pi 5.

#pragma once

#include "CreatorNoise.slang"
#include "Junk/Render/Material.slang"
#include "Junk/Render/ReflectionProbes.slang"
#include "Junk/Render/Shadows.slang"

/// How far behind its place `creatorPositionBehind` puts a point at most, in metres.
static const float BEHIND = 0.035;

/// The clip position of a point under clothes. It is drawn where it is, but as far as depth goes it lies further from
/// the camera, so that it does not show through what lies over it. `share`, from 0 to 1, tells how much further.
float4 creatorPositionBehind(float3 position, float share) {
    float4 drawn = junkClipPosition(position);
    const float4 behind = junkClipPosition(position + normalize(position - junkFrame.cameraPosition.xyz) * (BEHIND * share));
    drawn.z = behind.z / behind.w * drawn.w;
    return drawn;
}

/// Where a point lies in the first shadow cascade that holds it.
struct CreatorShadowPlace {
    /// In texels.
    float2 at;
    float depth;
    int cascade;
    /// Whether a cascade tells anything about the point and the light.
    bool isKnown;
};

/// Whether `light` casts its shadow into the cascades.
bool creatorHasCascades(JunkLight light) {
    return light.color.w > 0.5 && light.color.w < 1.5;
}

CreatorShadowPlace creatorShadowPlace(JunkLight light, float3 position, float3 normal) {
    CreatorShadowPlace place;
    place.at = float2(0.0);
    place.depth = 0.0;
    place.cascade = 0;
    place.isKnown = false;
    const uint cascades = creatorHasCascades(light) ? junkFrame.shadowCascadeCount : 0;
    for (uint cascade = 0; cascade < cascades && !place.isKnown; ++cascade) {
        const JunkShadow shadow = junkFrame.shadows[cascade];
        const float3 toLight = -light.directionType.xyz;
        const float3 moved = position + normal * (shadow.params.z * 1.5) + toLight * shadow.params.w;
        const float3 projected = mul(shadow.matrix, float4(moved, 1.0)).xyz;
        const float2 uv = float2(projected.x * 0.5 + 0.5, 0.5 - projected.y * 0.5);
        place.isKnown = all(uv >= 0.002) && all(uv <= 0.998) && projected.z >= 0.0 && projected.z <= 1.0;
        place.at = uv * shadow.params.y;
        place.depth = projected.z;
        place.cascade = int(shadow.params.x + 0.5);
    }
    return place;
}

/// How much light reaches `place`, from 0 to 1, blended between the four texels around it that are `stride` apart.
float creatorShadowOfFour(CreatorShadowPlace place, int stride) {
    const float2 coordinate = place.at / float(stride);
    const float2 corner = floor(coordinate);
    const float2 part = coordinate - corner;
    const int2 first = int2(corner);
    const float4 depths = float4(
        junkShadowTexel(false, first * stride, place.cascade),
        junkShadowTexel(false, (first + int2(1, 0)) * stride, place.cascade),
        junkShadowTexel(false, (first + int2(0, 1)) * stride, place.cascade),
        junkShadowTexel(false, (first + int2(1, 1)) * stride, place.cascade));
    const float4 lit = step(float4(place.depth), depths);
    const float2 rows = lerp(lit.xz, lit.yw, part.x);
    return lerp(rows.x, rows.y, part.y);
}

/// The size of the shadow map that the softness of `creatorShadow` is measured in texels of.
static const int CREATOR_SHADOW_TEXELS = 2048;

/// How many places of the shadow map `creatorShadow` averages, a multiple of four.
#if CREATOR_LEAN
static const int CREATOR_SHADOW_TAPS = 8;
#else
static const int CREATOR_SHADOW_TAPS = 16;
#endif
/// The turn from each of those places to the next, in radians: the golden angle, which spreads them evenly over a disc
/// with no two at the same distance along any line, so that the edge of a shadow neither follows the texels nor steps.
static const float CREATOR_SHADOW_TURN = 2.3999632;
/// How wide the disc is for a softness of one texel.
static const float CREATOR_SHADOW_SPREAD = 1.6;

/// Whether light reaches `place` at the texel that tap `tap` of a disc `reach` texels wide falls on, 1 or 0.
float creatorShadowTap(CreatorShadowPlace place, float reach, int tap) {
    const float turn = float(tap) * CREATOR_SHADOW_TURN;
    const float2 off = float2(cos(turn), sin(turn)) * (reach * sqrt((float(tap) + 0.5) / float(CREATOR_SHADOW_TAPS)));
    return step(place.depth, junkShadowTexel(false, int2(place.at + off), place.cascade));
}

/// How much of `light` reaches `position`, from 0 to 1. Through a cascade it is averaged over a disc around the point
/// that grows with `softness`, in texels of a map of `CREATOR_SHADOW_TEXELS`.
float creatorShadow(JunkLight light, float3 position, float3 normal, int softness = 2) {
    const CreatorShadowPlace place = creatorShadowPlace(light, position, normal);
    if (!place.isKnown) {
        return creatorHasCascades(light) ? 1.0 : junkLightShadow(light, position, normal);
    }
    const float texels = junkFrame.shadows[0].params.y;
    const float reach = CREATOR_SHADOW_SPREAD * max(float(softness) * texels / float(CREATOR_SHADOW_TEXELS), 1.0);
    float lit = 0.0;
    [ForceUnroll]
    for (int tap = 0; tap < CREATOR_SHADOW_TAPS; ++tap) {
        lit += creatorShadowTap(place, reach, tap);
    }
    return lit / float(CREATOR_SHADOW_TAPS);
}

/// How many texels lie between those `creatorShadowOfFew` reads.
static const int FEW_APART = 4;

/// What `creatorShadow` tells, from four texels only, for light that is blended between points anyway.
float creatorShadowOfFew(JunkLight light, float3 position) {
    const CreatorShadowPlace place = creatorShadowPlace(light, position, -light.directionType.xyz);
    if (!place.isKnown) {
        return creatorHasCascades(light) ? 1.0 : junkLightShadow(light, position, light.positionRange.xyz - position);
    }
    return creatorShadowOfFour(place, FEW_APART);
}

/// How much of the spread of the normals in a pixel makes its surface rougher, and the most it adds to the square of the
/// width of its highlights.
static const float CREATOR_SPREAD_SHARE = 0.5;
static const float CREATOR_MOST_SPREAD = 0.18;

/// The roughness that spreads highlights over all the ways the surface faces within a pixel, whose `normal` this is.
/// Without it, folds and edges narrower than a pixel flicker white. After Tokuyoshi and Kaplanyan, "Improved Geometric
/// Specular Antialiasing".
float creatorEvenRoughness(float roughness, float3 normal) {
    const float3 across = ddx(normal);
    const float3 down = ddy(normal);
    const float spread = CREATOR_SPREAD_SHARE * (dot(across, across) + dot(down, down));
    const float width = roughness * roughness;
    return sqrt(sqrt(saturate(width * width + min(spread, CREATOR_MOST_SPREAD))));
}

/// The GGX distribution times the height-correlated Smith visibility for `roughness`, perceptual.
float creatorHighlight(float roughness, float normalDotLight, float normalDotView, float normalDotHalf) {
    const float alpha = roughness * roughness;
    const float squared = alpha * alpha;
    const float denominator = normalDotHalf * normalDotHalf * (squared - 1.0) + 1.0;
    const float distribution = squared / (JUNK_PI * denominator * denominator);
    const float lightTerm = normalDotView * sqrt(normalDotLight * normalDotLight * (1.0 - squared) + squared);
    const float viewTerm = normalDotLight * sqrt(normalDotView * normalDotView * (1.0 - squared) + squared);
    return distribution * 0.5 / max(lightTerm + viewTerm, 1.0e-5);
}

float creatorFresnel(float reflectance, float cosine) {
    const float m = 1.0 - saturate(cosine);
    const float m2 = m * m;
    return reflectance + (1.0 - reflectance) * m2 * m2 * m;
}

/// The share of mirrored light that reaches a surface seeing `occlusion` of its surroundings.
float creatorMirrorOcclusion(float normalDotView, float occlusion, float roughness) {
    return saturate(pow(normalDotView + occlusion, exp2(-16.0 * roughness - 1.0)) - 1.0 + occlusion);
}
