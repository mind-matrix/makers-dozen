/// \file
/// Lighting the creator's material shaders share: a soft shadow, a microfacet highlight, occlusion of mirrored light,
/// and small noises.
///
/// Compiled with `CREATOR_LEAN`, shaders leave out what shows least, for devices like the Raspberry Pi 5.

#pragma once

#include "Junk/Render/Material.slang"
#include "Junk/Render/ReflectionProbes.slang"
#include "Junk/Render/Shadows.slang"

/// Whether the shader is drawing into a shadow map rather than the frame.
bool creatorCastsShadow() {
    return junkFrame.shadowCascadeCount == 0;
}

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

/// The light of `light`, one of the studio's lamps, which all shine in one direction, and the way to it in `toLight`.
float3 creatorLampLight(JunkLight light, out float3 toLight) {
    toLight = -light.directionType.xyz;
    return light.color.rgb;
}

/// Where a point lies in the first shadow cascade.
struct CreatorShadowPlace {
    /// In texels.
    float2 at;
    float depth;
    /// Whether the cascade tells anything about the point and the light.
    bool isKnown;
};

CreatorShadowPlace creatorShadowPlace(JunkLight light, float3 position, float3 normal) {
    CreatorShadowPlace place;
    place.at = float2(0.0);
    place.depth = 0.0;
    place.isKnown = light.color.w > 0.5 && light.color.w < 1.5 && junkFrame.shadowCascadeCount > 0;
    if (place.isKnown) {
        const JunkShadow shadow = junkFrame.shadows[0];
        const float3 toLight = -light.directionType.xyz;
        const float3 moved = position + normal * (shadow.params.z * 1.5) + toLight * shadow.params.w;
        const float3 projected = mul(shadow.matrix, float4(moved, 1.0)).xyz;
        const float2 uv = float2(projected.x * 0.5 + 0.5, 0.5 - projected.y * 0.5);
        place.isKnown = all(uv >= 0.002) && all(uv <= 0.998) && projected.z >= 0.0 && projected.z <= 1.0;
        place.at = uv * shadow.params.y;
        place.depth = projected.z;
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
        junkShadowTexel(false, first * stride, 0),
        junkShadowTexel(false, (first + int2(1, 0)) * stride, 0),
        junkShadowTexel(false, (first + int2(0, 1)) * stride, 0),
        junkShadowTexel(false, (first + int2(1, 1)) * stride, 0));
    const float4 lit = step(float4(place.depth), depths);
    const float2 rows = lerp(lit.xz, lit.yw, part.x);
    return lerp(rows.x, rows.y, part.y);
}

/// How much of `light` reaches `position` through the first shadow cascade, from 0 to 1, averaged over a smooth window
/// of four by four texels, `stride` apart, or in lean shaders over two by two.
float creatorShadow(JunkLight light, float3 position, float3 normal, int stride = 2) {
    const CreatorShadowPlace place = creatorShadowPlace(light, position, normal);
    if (!place.isKnown) {
        return 1.0;
    }
#if CREATOR_LEAN
    return creatorShadowOfFour(place, stride);
#else
    const float2 coordinate = place.at / float(stride);
    const float2 corner = floor(coordinate);
    const float2 part = coordinate - corner;
    const float2 inverse = 1.0 - part;
    const float2 weights[4] = {
        inverse * inverse * inverse,
        3.0 * part * part * part - 6.0 * part * part + 4.0,
        3.0 * inverse * inverse * inverse - 6.0 * inverse * inverse + 4.0,
        part * part * part};
    const int2 first = int2(corner) - 1;
    float lit = 0.0;
    [ForceUnroll]
    for (int row = 0; row < 4; ++row) {
        const float4 depths = float4(
            junkShadowTexel(false, (first + int2(0, row)) * stride, 0),
            junkShadowTexel(false, (first + int2(1, row)) * stride, 0),
            junkShadowTexel(false, (first + int2(2, row)) * stride, 0),
            junkShadowTexel(false, (first + int2(3, row)) * stride, 0));
        lit += dot(
                   step(float4(place.depth), depths),
                   float4(weights[0].x, weights[1].x, weights[2].x, weights[3].x)) *
               weights[row].y;
    }
    return lit * (1.0 / 36.0);
#endif
}

/// How many texels lie between those `creatorShadowOfFew` reads.
static const int FEW_APART = 4;

/// What `creatorShadow` tells, from four texels only, for light that is blended between points anyway.
float creatorShadowOfFew(JunkLight light, float3 position) {
    const CreatorShadowPlace place = creatorShadowPlace(light, position, -light.directionType.xyz);
    return place.isKnown ? creatorShadowOfFour(place, FEW_APART) : 1.0;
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
