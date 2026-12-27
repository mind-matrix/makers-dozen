/// \file
/// What the shaders of vehicles share: the table with the looks and the dents of all vehicles, one row for each, and
/// the vertex stage that bends a body by its dents.
///
/// A row holds two texels for each `MakersDozen::Vehicles::Finish`, then the texels `COLUMN_*`, then the displacements
/// of a lattice around the body.
///
/// Compiled with `VEHICLE_LEAN`, shaders leave out what shows least, for devices like the Raspberry Pi 5.

#pragma once

#include "Junk/Render/Material.slang"
#include "Junk/Render/ReflectionProbes.slang"
#include "Junk/Render/Shadows.slang"
#if JUNK_LOD_FADE
#include "Junk/Render/LodFade.slang"
#endif

[[vk::binding(0, 2)]]
Texture2D vehicleTable;

/// rgb: the second colour. w: the `Livery`.
static const int COLUMN_LIVERY = 56;
/// How dirty, how worn and how tinted the vehicle is, and a number of its own.
static const int COLUMN_STATE = 57;
/// How brightly the head lamps, the tail lamps, the brake lamps and the reversing lamps shine.
static const int COLUMN_LAMPS = 58;
/// How brightly the indicators and the beacons shine, left and right.
static const int COLUMN_SIGNALS = 59;
/// The heights of the line under the shoulder and of the edge of the roof, and how brightly the work lamps shine.
static const int COLUMN_HEIGHTS = 60;
/// How much the paint glitters and changes its colour with the view.
static const int COLUMN_PAINT = 61;
/// The corner of the lattice, and one over the size of its cells.
static const int COLUMN_LATTICE = 62;
static const int COLUMN_CELLS = 63;
static const int COLUMN_DENTS = 64;
static const int3 LATTICE = int3(6, 5, 14);

/// The values of `MakersDozen::Vehicles::Finish` whose vertices are read in a way of their own.
static const uint FINISH_RUBBER = 4;
static const uint FINISH_OWN = 25;

struct VehicleVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
    [[vk::location(JUNK_LOCATION_TEXCOORD0)]] float2 place;
    /// x: how much light from all around reaches it. yzw: the colour of `FINISH_OWN`, encoded as sRGB.
    [[vk::location(JUNK_LOCATION_COLOR0)]] float4 shade;
    /// x: the `Finish`. y: which of its patterns it shows.
    [[vk::location(JUNK_LOCATION_JOINTS0)]] uint4 look;
};

struct VehicleVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] float3 worldNormal;
    /// xyz: the place on the vehicle at rest, or on the wheel. w: how crumpled the metal is there, from 0 to 1.
    [[vk::location(2)]] float4 rest;
    /// xy: the place on the part; on tyres, x is how far around it is and y how far it faces sideways. z: how much
    /// light from all around reaches it.
    [[vk::location(3)]] float3 place;
    /// x: the `Finish`. y: its pattern, or the colour of `FINISH_OWN` as 0xRRGGBB. z: the row of the vehicle. w: 1 on a
    /// wheel.
    [[vk::location(4)]] nointerpolation uint4 look;
};

/// How a dented body moved at one place.
struct VehicleDent {
    float3 displacement;
    float crumpled;
    /// How the displacement along the normal changes along each axis.
    float3 slope;
};

VehicleDent vehicleDent(int row, float3 rest, float3 normal) {
    const float3 corner = vehicleTable.Load(int3(COLUMN_LATTICE, row, 0)).xyz;
    const float3 cells = vehicleTable.Load(int3(COLUMN_CELLS, row, 0)).xyz;
    const float3 at = clamp((rest - corner) * cells, float3(0.0), float3(LATTICE - 1) - 0.001);
    const int3 first = int3(at);
    const float3 part = at - float3(first);
    VehicleDent dent;
    dent.displacement = float3(0.0);
    dent.crumpled = 0.0;
    dent.slope = float3(0.0);
    for (int index = 0; index < 8; ++index) {
        const int3 step = int3(index & 1, (index >> 1) & 1, (index >> 2) & 1);
        const int3 node = first + step;
        const float4 texel =
            vehicleTable.Load(int3(COLUMN_DENTS + node.x + LATTICE.x * (node.y + LATTICE.y * node.z), row, 0));
        const float3 weight = lerp(1.0 - part, part, float3(step));
        const float share = weight.x * weight.y * weight.z;
        dent.displacement += texel.xyz * share;
        dent.crumpled += texel.w * share;
        const float3 sign = float3(step) * 2.0 - 1.0;
        dent.slope += dot(texel.xyz, normal) * sign * cells * weight.yxx * weight.zzy;
    }
    return dent;
}

float vehicleHash(float3 at) {
    const float3 p = frac(at * 0.1031);
    const float3 q = p + dot(p, p.zyx + 31.32);
    return frac((q.x + q.y) * q.z);
}

/// Turns the lattice of the noise against the axes of the vehicle, on whose flat sides its squares would show.
static const float3x3 LATTICE_TURN =
    float3x3(0.7071, 0.0, 0.7071, 0.4082, 0.8165, -0.4082, -0.5774, 0.5774, 0.5774);

/// Smooth noise of one lattice cell per unit, from 0 to 1.
float vehicleNoise(float3 at) {
    const float3 turned = mul(LATTICE_TURN, at);
    const float3 cell = floor(turned);
    const float3 part = turned - cell;
    const float3 blend = part * part * (3.0 - 2.0 * part);
    const float2 low = lerp(
        float2(vehicleHash(cell), vehicleHash(cell + float3(0.0, 1.0, 0.0))),
        float2(vehicleHash(cell + float3(1.0, 0.0, 0.0)), vehicleHash(cell + float3(1.0, 1.0, 0.0))),
        blend.x);
    const float2 high = lerp(
        float2(vehicleHash(cell + float3(0.0, 0.0, 1.0)), vehicleHash(cell + float3(0.0, 1.0, 1.0))),
        float2(vehicleHash(cell + float3(1.0, 0.0, 1.0)), vehicleHash(cell + float3(1.0, 1.0, 1.0))),
        blend.x);
    return lerp(lerp(low.x, low.y, blend.y), lerp(high.x, high.y, blend.y), blend.z);
}

/// How the folds of crumpled metal move `rest`, for each unit of how crumpled it is, in metres.
float3 vehicleFolds(float3 rest) {
    const float3 at = rest * 7.0;
    return (float3(vehicleNoise(at), vehicleNoise(at + 19.0), vehicleNoise(at + 37.0)) - 0.5) * 0.10;
}

[shader("vertex")]
VehicleVaryings vertexMain(
    VehicleVertex input,
    [[vk::location(JUNK_LOCATION_INSTANCE_MODEL0)]] JunkInstance instance,
    /// x: the row of the vehicle. y: 1 when the body has dents. z: 1 on a wheel.
    [[vk::location(JUNK_LOCATION_INSTANCE_LIGHTMAP_REGION)]] float4 vehicle) {
    const int row = int(vehicle.x + 0.5);
    float3 position = input.position;
    float3 normal = input.normal;
    float crumpled = 0.0;
    if (vehicle.y > 0.5) {
        const VehicleDent dent = vehicleDent(row, input.position, input.normal);
        position += dent.displacement;
        if (dent.crumpled > 0.0) {
            position += vehicleFolds(input.position) * dent.crumpled;
        }
        normal = normalize(normal - dent.slope);
        crumpled = dent.crumpled;
    }
    VehicleVaryings output;
    output.worldPosition = junkInstanceWorldPosition(instance, position);
    output.worldNormal = junkInstanceWorldNormal(instance, normal);
    output.position = junkClipPosition(output.worldPosition);
    output.rest = float4(input.position, crumpled);
    const float2 place = input.look.x == FINISH_RUBBER ? float2(input.place.x, abs(input.normal.x)) : input.place;
    output.place = float3(place, input.shade.x);
    const uint3 colour = uint3(input.shade.yzw * 255.0 + 0.5);
    const uint pattern = input.look.x == FINISH_OWN ? colour.x * 65536u + colour.y * 256u + colour.z : input.look.y;
    output.look = uint4(input.look.x, pattern, uint(row), vehicle.z > 0.5 ? 1u : 0u);
    return output;
}

/// The GGX distribution times the height-correlated Smith visibility for `roughness`, perceptual.
float vehicleHighlight(float roughness, float normalDotLight, float normalDotView, float normalDotHalf) {
    const float alpha = roughness * roughness;
    const float squared = max(alpha * alpha, 1.0e-6);
    const float denominator = normalDotHalf * normalDotHalf * (squared - 1.0) + 1.0;
    const float distribution = squared / (JUNK_PI * denominator * denominator);
    const float lightTerm = normalDotView * sqrt(normalDotLight * normalDotLight * (1.0 - squared) + squared);
    const float viewTerm = normalDotLight * sqrt(normalDotView * normalDotView * (1.0 - squared) + squared);
    return distribution * 0.5 / max(lightTerm + viewTerm, 1.0e-5);
}

float vehicleFresnel(float cosine) {
    const float m = 1.0 - saturate(cosine);
    const float m2 = m * m;
    return m2 * m2 * m;
}

/// The roughness that spreads highlights over all the ways the surface faces within a pixel, whose `normal` this is.
/// After Tokuyoshi and Kaplanyan, "Improved Geometric Specular Antialiasing".
float vehicleEvenRoughness(float roughness, float3 normal) {
    const float3 across = ddx(normal);
    const float3 down = ddy(normal);
    const float spread = min(0.5 * (dot(across, across) + dot(down, down)), 0.18);
    const float width = roughness * roughness;
    return sqrt(sqrt(saturate(width * width + spread)));
}
