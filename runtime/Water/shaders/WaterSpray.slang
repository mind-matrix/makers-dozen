/// \file
/// Puffs of drops that boats throw up, each on a rectangle that faces the eye and lies along its way.

#include "Junk/Render/Material.slang"

[[vk::binding(0, 2)]]
Texture2D ripples;
[[vk::binding(1, 2)]]
SamplerState repeating;

/// How much of the pattern of the ripples a puff shows.
static const float PATTERN = 0.17;
/// How much longer a puff is along its way for each metre a second that it flies, and by how much at most.
static const float STRETCHING = 0.22;
static const float LONGEST = 3.0;
/// How many drops fit across a puff, and how much of what is behind them they and the mist between them hide.
static const float DROPS = 4.0;
static const float DROPS_HIDE = 0.85;
static const float MIST_HIDES = 0.55;
/// How far above the water a puff shows fully, in metres.
static const float CLEAR = 0.16;
/// How much of the light that falls on them drops scatter to the eye.
static const float WHITENESS = 0.80;

struct SprayVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 middle;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 velocity;
    [[vk::location(JUNK_LOCATION_TEXCOORD0)]] float2 corner;
    /// x: the height of the water below it.
    [[vk::location(JUNK_LOCATION_TEXCOORD1)]] float2 water;
    /// The radius, how much it hides, how it differs from the others and the share of its life.
    [[vk::location(JUNK_LOCATION_COLOR0)]] float4 puff;
};

struct SprayVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 corner;
    /// Where the fragment is in the pattern of the drops.
    [[vk::location(1)]] float2 pattern;
    /// rgb: the light that the drops scatter. a: how much they hide.
    [[vk::location(2)]] float4 light;
    /// x: how far the drops have come apart, from 0 to 1. y: how high it is above the water.
    [[vk::location(3)]] float2 state;
};

[shader("vertex")]
SprayVaryings vertexMain(
    SprayVertex input,
    [[vk::location(JUNK_LOCATION_INSTANCE_MODEL0)]] JunkInstance instance) {
    const float3 middle = junkInstanceWorldPosition(instance, input.middle);
    const float3 toEye = normalize(junkFrame.cameraPosition.xyz - middle);
    const float3 seen = input.velocity - toEye * dot(input.velocity, toEye);
    const float speed = length(seen);
    const float3 along = speed > 0.01 ? seen / speed : normalize(cross(toEye, float3(1.0, 0.0, 0.0)));
    const float3 across = cross(toEye, along);
    const float stretched = min(1.0 + STRETCHING * speed, LONGEST);
    const float3 position =
        middle + (across * input.corner.x + along * (input.corner.y * stretched)) * input.puff.x;

    SprayVaryings output;
    output.position = junkClipPosition(position);
    output.corner = input.corner;
    output.pattern = input.corner * float2(1.0, 0.5 + 0.5 * stretched) + float2(input.puff.z, input.puff.z * 7.31) * 9.0;
    output.state = float2(input.puff.w, position.y - input.water.x);
    float3 light = junkAmbientLight(float3(0.0, 1.0, 0.0));
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight lamp = junkFrame.lights[index];
        float3 toLight;
        const float3 arriving = junkIncidentLight(lamp, middle, toLight);
        light += arriving * ((0.6 + 0.4 * saturate(-dot(toLight, toEye))) / JUNK_PI);
    }
    output.light = float4(light * WHITENESS, input.puff.y);
    return output;
}

/// A drop of its own size and place in each cell of `at`.
float sprayDrops(float2 at, float size) {
    const float2 cell = floor(at);
    const float3 chance = frac(sin(float3(
        dot(cell, float2(12.99, 78.23)), dot(cell, float2(39.35, 11.14)), dot(cell, float2(73.16, 52.24)))) * 4375.85);
    const float2 off = frac(at) - 0.5 - (chance.xy - 0.5) * 0.6;
    const float radius = size * chance.z * chance.z;
    return saturate((radius - length(off)) / (0.5 * radius + 0.02));
}

[shader("fragment")]
float4 fragmentMain(SprayVaryings input) : SV_Target0 {
    const float inside = saturate(1.0 - dot(input.corner, input.corner));
    const float torn = ripples.Sample(repeating, input.pattern * PATTERN).a;
    const float mist = inside * saturate(1.2 * inside + 0.35 - torn) * (1.0 - 0.7 * input.state.x);
    const float drops = sprayDrops(input.pattern * DROPS, 0.55 * sqrt(inside));
    const float above = saturate(input.state.y / CLEAR);
    const float cover = (1.0 - (1.0 - drops * DROPS_HIDE) * (1.0 - mist * MIST_HIDES)) * input.light.a * above;
    return junkOutputColor(input.light.rgb, cover);
}
