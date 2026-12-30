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
/// The heights of the line under the shoulder and of the edge of the roof, how brightly the work lamps shine, and how
/// wide the bodywork is against that of a car.
static const int COLUMN_HEIGHTS = 60;
/// How much the paint glitters and changes its colour with the view, and how large what a livery draws is against that on
/// a car.
static const int COLUMN_PAINT = 61;
/// The corner of the lattice, and one over the size of its cells.
static const int COLUMN_LATTICE = 62;
static const int COLUMN_CELLS = 63;
static const int COLUMN_DENTS = 64;
static const int3 LATTICE = int3(9, 7, 24);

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
    /// x: the `Finish`. y: its pattern, or the colour of `FINISH_OWN` as 0xRRGGBB and above it the pattern. z: the row of the vehicle. w: 1 on a
    /// wheel, plus twice the number of the tile with its scratches, from 1 on.
    [[vk::location(4)]] nointerpolation uint4 look;
};

/// How a dented body moved at one place.
struct VehicleDent {
    float3 displacement;
    float crumpled;
    float3 normal;
};

/// Weighs the places of the lattice around `rest` by a quadratic B-spline, as `MakersDozen::Vehicles::DentField::at`
/// does, and turns `normal` with the surface.
VehicleDent vehicleDent(int row, float3 rest, float3 normal) {
    const float3 corner = vehicleTable.Load(int3(COLUMN_LATTICE, row, 0)).xyz;
    const float3 cells = vehicleTable.Load(int3(COLUMN_CELLS, row, 0)).xyz;
    const float3 at = clamp((rest - corner) * cells, float3(0.0), float3(LATTICE - 1));
    const int3 middle = int3(at + 0.5);
    const float3 off = at - float3(middle);
    const float3 weights[3] = {0.5 * (0.5 - off) * (0.5 - off), 0.75 - off * off, 0.5 * (0.5 + off) * (0.5 + off)};
    const float3 slopes[3] = {(off - 0.5) * cells, -2.0 * off * cells, (off + 0.5) * cells};
    float4 sum = float4(0.0);
    float3 alongX = float3(1.0, 0.0, 0.0);
    float3 alongY = float3(0.0, 1.0, 0.0);
    float3 alongZ = float3(0.0, 0.0, 1.0);
    for (int index = 0; index < 27; ++index) {
        const int3 step = int3(index % 3, (index / 3) % 3, index / 9);
        const int3 node = clamp(middle + step - 1, int3(0), LATTICE - 1);
        const float4 texel =
            vehicleTable.Load(int3(COLUMN_DENTS + node.x + LATTICE.x * (node.y + LATTICE.y * node.z), row, 0));
        const float3 weight = float3(weights[step.x].x, weights[step.y].y, weights[step.z].z);
        sum += texel * (weight.x * weight.y * weight.z);
        alongX += texel.xyz * (slopes[step.x].x * weight.y * weight.z);
        alongY += texel.xyz * (weight.x * slopes[step.y].y * weight.z);
        alongZ += texel.xyz * (weight.x * weight.y * slopes[step.z].z);
    }
    VehicleDent dent;
    dent.displacement = sum.xyz;
    dent.crumpled = sum.w;
    dent.normal = normalize(
        normal.x * cross(alongY, alongZ) + normal.y * cross(alongZ, alongX) + normal.z * cross(alongX, alongY));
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

/// How far `at` is from the nearest edge between irregular cells of about one unit, and a number for its cell.
float2 vehicleCells(float2 at) {
    const float2 cell = floor(at);
    float nearest = 8.0;
    float second = 8.0;
    float own = 0.0;
    for (int index = 0; index < 9; ++index) {
        const float2 other = cell + float2(float(index % 3) - 1.0, float(index / 3) - 1.0);
        const float2 middle =
            other + float2(vehicleHash(float3(other, 1.0)), vehicleHash(float3(other, 5.0)));
        const float away = length(at - middle);
        if (away < nearest) {
            second = nearest;
            nearest = away;
            own = vehicleHash(float3(other, 9.0));
        } else {
            second = min(second, away);
        }
    }
    return float2(second - nearest, own);
}

/// How far crumpled metal stands out at `rest`, in metres, for metal that is completely crumpled: hollows between
/// sharp creases, which run across the vehicle rather than along it. `crease` is 0 on the large creases and grows away
/// from them.
float vehicleFolds(float3 rest, out float crease) {
    const float3 at = rest * float3(1.3, 2.1, 2.3);
    crease = abs(vehicleNoise(at + 7.0) - 0.5);
    const float small = abs(vehicleNoise(at * 2.7 + 23.0) - 0.5);
    return 0.036 - crease * 0.190 - small * 0.065;
}

/// How much of its folds metal shows that is crumpled by `crumpled`.
float vehicleFolded(float crumpled) {
    return smoothstep(0.12, 0.85, crumpled);
}

[shader("vertex")]
VehicleVaryings vertexMain(
    VehicleVertex input,
    [[vk::location(JUNK_LOCATION_INSTANCE_MODEL0)]] JunkInstance instance,
    /// x: the row of the vehicle. y: 1 when the body has dents. z: 1 on a wheel. w: the number of the tile with its
    /// scratches, from 1 on, or 0.
    [[vk::location(JUNK_LOCATION_INSTANCE_LIGHTMAP_REGION)]] float4 vehicle) {
    const int row = int(vehicle.x + 0.5);
    float3 position = input.position;
    float3 normal = input.normal;
    float crumpled = 0.0;
    if (vehicle.y > 0.5) {
        const VehicleDent dent = vehicleDent(row, input.position, input.normal);
        normal = dent.normal;
        position += dent.displacement;
        if (dent.crumpled > 0.0) {
            float crease;
            position += normal * (vehicleFolds(input.position, crease) * vehicleFolded(dent.crumpled));
        }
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
    const uint own = input.look.y * 16777216u + colour.x * 65536u + colour.y * 256u + colour.z;
    const uint pattern = input.look.x == FINISH_OWN ? own : input.look.y;
    output.look = uint4(input.look.x, pattern, uint(row), (vehicle.z > 0.5 ? 1u : 0u) + 2u * uint(vehicle.w + 0.5));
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
