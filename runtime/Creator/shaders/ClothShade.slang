/// \file
/// The light and dark a garment has of itself, for painting its cloth and what is printed on it.

#pragma once

/// How light plain cloth is in the texture of a garment's cut, and the power that makes light of it.
static const float PLAIN = 178.0 / 255.0;
static const float LIGHT = 2.2;
/// The undyed threads that show where cloth is worn, and the most that shows of them.
static const float3 WORN_OFF = float3(0.42, 0.47, 0.52);
static const float MOST_WORN = 0.42;
/// Up to which share a texel lies outside of a zone and from which on it is all inside: the maps of the zones are neither
/// quite empty nor quite full.
static const float ZONE_FROM = 0.15;
static const float ZONE_TO = 0.70;

/// A place of a garment, from the texel `stored` of its cut. x: how much of it is trim. y: how much is buttons and such.
/// z: how much light its shape gives back.
float3 cutAt(float4 stored) {
    return float3(saturate((stored.rb - ZONE_FROM) / (ZONE_TO - ZONE_FROM)), pow(stored.a / PLAIN, LIGHT));
}

/// `colour`, which covers `cover` of the cloth, where the cloth's shape gives back `light` and it has worn off as much
/// as `fading` tells.
float3 shaded(float3 colour, float cover, float light, float fading) {
    const float worn = MOST_WORN * (1.0 - exp(-max(light - 1.0, 0.0) * fading / MOST_WORN));
    return lerp(colour * lerp(light, min(light, 1.0), min(fading, 1.0)), WORN_OFF * cover, worn);
}
