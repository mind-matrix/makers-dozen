/// \file
/// The surface of a lake: waves and ripples that mirror what is around, the wakes and the foam on it, and the openings
/// that hulls keep free of it.
///
/// Compiled with `WATER_LEAN`, the shader leaves out what shows least, for devices like the Raspberry Pi 5.

#include "Junk/Render/Material.slang"
#include "Junk/Render/ReflectionProbes.slang"
#include "Junk/Render/Shadows.slang"

struct WaterMaterial {
    /// Of each train of waves: how much its phase grows with each metre along x and z, half its height, and its phase.
    float4 train0;
    float4 train1;
    float4 train2;
    float4 train3;
    float4 train4;
    float4 train5;
    /// rgb: the colour of deep water. w: the largest slope of the ripples.
    float4 deep;
    /// rgb: the colour where light shines through crests. w: how high waves are at most.
    float4 crests;
    /// xy: the middle of the map of wakes. z: its width. w: the height of a wake that a texel can hold.
    float4 window;
    /// xy: the wind. z: the time in seconds. w: how much larger than its mesh the surface is.
    float4 weather;
    /// x: how many hulls keep water out. y: how many boats are mirrored. z: after how many metres haze covers half of
    /// the water; 0 for a surface that ends nearby.
    float4 counts;
    /// The first three columns take the world to the space of a hull. The last one is where its box starts along z and
    /// one over how long that is, then the same along y.
    float4x4 hull0;
    float4x4 hull1;
    float4x4 hull2;
    float4x4 hull3;
    /// The first three columns take the world to the space of a mirrored boat. The last one is the oval outline of its
    /// hull: the middle along z, one over half its length and half its width, and how high it is.
    float4x4 mirror0;
    float4x4 mirror1;
    float4x4 mirror2;
    float4x4 mirror3;
    float4 mirror0Colour;
    float4 mirror1Colour;
    float4 mirror2Colour;
    float4 mirror3Colour;
    /// The sails of a mirrored boat. Its columns are a corner and the ways to the two others. w of each: the colour.
    float4x4 mirror0Sail0;
    float4x4 mirror0Sail1;
    float4x4 mirror1Sail0;
    float4x4 mirror1Sail1;
    float4x4 mirror2Sail0;
    float4x4 mirror2Sail1;
    float4x4 mirror3Sail0;
    float4x4 mirror3Sail1;
};

[[vk::binding(0, 2)]]
ConstantBuffer<WaterMaterial> material;
[[vk::binding(1, 2)]]
Texture2D ripples;
[[vk::binding(2, 2)]]
Texture2D wakes;
[[vk::binding(3, 2)]]
Texture2D hulls;
[[vk::binding(4, 2)]]
SamplerState repeating;
[[vk::binding(5, 2)]]
SamplerState clamping;

/// How far apart the rings of the surface are, against how far they are from the middle.
#ifdef WATER_LEAN
static const float RING_SPACING = 0.14;
#else
static const float RING_SPACING = 0.085;
#endif
/// The least and the greatest half width that the texture of the hulls holds.
static const float LEAST_WIDTH = -0.5;
static const float WIDEST_HULL = 1.5;
static const float HULL_PLACES = 16.0;
/// Each hull has two rows, for the lower and the upper four of its heights.
static const float HULL_ROWS = 8.0;
static const float WAKE_CELL = 0.4;
/// The lowest direction, as a sine, that water mirrors.
static const float LEVEL = 0.012;
static const float BACKDROP_BLUR = 0.10;
/// How far ripples of a slope of 1 move the edges of shadows.
static const float SHADOW_SWAY = 0.55;
/// How long and wide a mirrored hull is at the water, against its deck, and how much of the light its sides get.
static const float WATERLINE = 0.86;
static const float HULL_LIGHT = 0.45;

struct WaterVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    /// How far it is from the middle of the surface.
    [[vk::location(1)]] float away;
};

struct WaterVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
};

float4 waterTrain(uint index) {
    switch (index) {
        case 0:
            return material.train0;
        case 1:
            return material.train1;
        case 2:
            return material.train2;
        case 3:
            return material.train3;
        case 4:
            return material.train4;
        default:
            return material.train5;
    }
}

/// The height of the waves at `at` and, in yz, how they slope along x and z. Waves shorter than `finest` are left out.
float3 waterWaves(float2 at, float finest) {
    float3 sum = float3(0.0);
    for (uint index = 0; index < 6; ++index) {
        const float4 train = waterTrain(index);
        const float shown = saturate(JUNK_PI / (length(train.xy) * max(finest, 1.0e-3)) - 1.0);
        float sine;
        float cosine;
        sincos(dot(train.xy, at) + train.w, sine, cosine);
        sum += float3(sine, train.xy * cosine) * (train.z * shown);
    }
    return sum;
}

/// How much of the map of wakes shows at `at`: nothing where it ends.
float waterWakeShare(float2 at) {
    const float2 off = abs(at - material.window.xy) / (0.5 * material.window.z);
    return saturate((0.96 - max(off.x, off.y)) * 8.0);
}

float waterWakeHeight(float texel) {
    const float root = (texel - 128.0 / 255.0) * 2.0;
    return root * abs(root) * material.window.w;
}

[shader("vertex")]
WaterVaryings vertexMain(
    WaterVertex input,
    [[vk::location(JUNK_LOCATION_INSTANCE_MODEL0)]] JunkInstance instance) {
    WaterVaryings output;
    output.worldPosition = junkInstanceWorldPosition(instance, input.position);
    output.away = length(input.position.xz) * material.weather.w;
    const float2 at = output.worldPosition.xz;
    output.worldPosition.y += waterWaves(at, output.away * RING_SPACING).x;
    const float share = waterWakeShare(at) * saturate(2.0 - output.away * RING_SPACING);
    if (share > 0.0) {
        const float texel = wakes.SampleLevel(repeating, at / material.window.z, 0.0).r;
        output.worldPosition.y += waterWakeHeight(texel) * share;
    }
    output.position = junkClipPosition(output.worldPosition);
    return output;
}

/// Whether `at` is in the room inside of the hull `index`, which `hull` reads.
bool waterIsIn(float4x4 hull, uint index, float3 at) {
    const float3 local = mul(float4(at, 1.0), hull).xyz;
    const float along = (local.z - hull[0][3]) * hull[1][3];
    const float up = (local.y - hull[2][3]) * hull[3][3];
    if (along < 0.0 || along > 1.0 || up < 0.0 || up > 1.0) {
        return false;
    }
    const float across = (along * (HULL_PLACES - 1.0) + 0.5) / HULL_PLACES;
    const float2 rows = (float2(float(2 * index), float(2 * index + 1)) + 0.5) / HULL_ROWS;
    const float4 low = hulls.SampleLevel(clamping, float2(across, rows.x), 0.0);
    const float4 high = hulls.SampleLevel(clamping, float2(across, rows.y), 0.0);
    const float row = up * 7.0;
    const float4 lowShares = saturate(1.0 - abs(row - float4(0.0, 1.0, 2.0, 3.0)));
    const float4 highShares = saturate(1.0 - abs(row - float4(4.0, 5.0, 6.0, 7.0)));
    const float share = dot(low, lowShares) + dot(high, highShares);
    return abs(local.x) < lerp(LEAST_WIDTH, WIDEST_HULL, share);
}

bool waterIsKeptOut(float3 at) {
    const float count = material.counts.x;
    return (count > 0.5 && waterIsIn(material.hull0, 0, at)) || (count > 1.5 && waterIsIn(material.hull1, 1, at)) ||
           (count > 2.5 && waterIsIn(material.hull2, 2, at)) || (count > 3.5 && waterIsIn(material.hull3, 3, at));
}

/// How much of what the water mirrors towards `way` the boxes on it hide.
float waterMirroredBoxes(float3 position, float3 way) {
    float hidden = 0.0;
    const uint count = min(junkFrame.occluderCount, JUNK_MAX_OCCLUDERS);
    for (uint index = 0; index < count; ++index) {
        const JunkOccluder box = junkFrame.occluders[index];
        const float3 axes[3] = {box.axis0Radius.xyz, box.axis1Strength.xyz, box.axis2Softness.xyz};
        const float3 from = position - box.centerRange.xyz;
        float3 start;
        float3 step;
        for (int axis = 0; axis < 3; ++axis) {
            const float squared = max(dot(axes[axis], axes[axis]), 1.0e-6);
            start[axis] = dot(from, axes[axis]) / squared;
            step[axis] = dot(way, axes[axis]) / squared;
        }
        const float3 inverse = 1.0 / (step + select(abs(step) < 1.0e-5, float3(1.0e-5), float3(0.0)));
        const float3 near = min((-1.0 - start) * inverse, (1.0 - start) * inverse);
        const float3 far = max((-1.0 - start) * inverse, (1.0 - start) * inverse);
        const float enter = max(max(near.x, near.y), max(near.z, 0.0));
        const float leave = min(min(far.x, far.y), far.z);
        const float blur = 0.08 + 0.12 * enter;
        hidden = max(hidden, smoothstep(-blur, blur, leave - enter) * smoothstep(-0.2, 0.1, leave));
    }
    return hidden;
}

/// The light that water mirrors from boats, and how much of what is behind them they hide.
struct WaterMirrored {
    /// Weighed with `hidden`.
    float3 light;
    float hidden;
    /// How far away the nearest thing that it mirrors is.
    float away;
};

/// Adds a mirrored thing that covers `share`, in front of or behind the ones before it.
void waterCover(inout WaterMirrored seen, float3 light, float share, float away) {
    if (share <= 0.0) {
        return;
    }
    const bool isNearest = away < seen.away;
    seen.light = isNearest ? light * share + seen.light * (1.0 - share) : seen.light + light * (share * (1.0 - seen.hidden));
    seen.hidden = 1.0 - (1.0 - seen.hidden) * (1.0 - share);
    seen.away = min(seen.away, away);
}

void waterMirrorSail(inout WaterMirrored seen, float4x4 sail, float3 from, float3 way, float3 arriving) {
    const float3 colour = float3(sail[3][0], sail[3][1], sail[3][2]);
    if (colour.x + colour.y + colour.z <= 0.0) {
        return;
    }
    const float3 corner = float3(sail[0][0], sail[1][0], sail[2][0]);
    const float3 first = float3(sail[0][1], sail[1][1], sail[2][1]);
    const float3 second = float3(sail[0][2], sail[1][2], sail[2][2]);
    const float3 across = cross(way, second);
    const float area = dot(first, across);
    if (abs(area) < 1.0e-4) {
        return;
    }
    const float3 off = from - corner;
    const float u = dot(off, across) / area;
    const float3 other = cross(off, first);
    const float v = dot(way, other) / area;
    const float away = dot(second, other) / area;
    if (away < 0.0) {
        return;
    }
    const float blur = 0.015 + 0.010 * away;
    const float inside = min(min(u, v), 1.0 - u - v);
    waterCover(seen, colour * arriving, smoothstep(-blur, blur, inside), away);
}

void waterMirrorBoat(
    inout WaterMirrored seen,
    float4x4 boat,
    float3 colour,
    float4x4 sail0,
    float4x4 sail1,
    float3 at,
    float3 way,
    float3 arriving) {
    const float3 from = mul(float4(at, 1.0), boat).xyz;
    const float3 along = mul(float4(way, 0.0), boat).xyz;
    waterMirrorSail(seen, sail0, from, along, arriving);
    waterMirrorSail(seen, sail1, from, along, arriving);
    const float2 inverse = float2(boat[2][3], boat[1][3]);
    const float2 start = (from.xz - float2(0.0, boat[0][3])) * inverse;
    const float2 step = along.xz * inverse;
    const float a = max(dot(step, step), 1.0e-6);
    const float b = dot(start, step);
    const float c = dot(start, start) - 1.0;
    const float away = max((-b - sqrt(max(b * b - a * c, 0.0))) / a, 0.0);
    const float nearest = -b / a;
    if (nearest < 0.0 && c > 0.0) {
        return;
    }
    const float2 closest = start + step * max(nearest, 0.0);
    const float height = from.y + along.y * away;
    const float blur = 0.03 + 0.10 * away;
    const float flared = lerp(WATERLINE, 1.0, saturate(height / boat[3][3]));
    const float beside = smoothstep(flared + blur, flared - blur, length(closest));
    const float below = smoothstep(boat[3][3] + blur * boat[3][3], boat[3][3] - blur * boat[3][3], height);
    waterCover(seen, colour * arriving * HULL_LIGHT, beside * below, away);
}

/// What the water at `at` mirrors of the boats towards `way`, on which `arriving` falls.
WaterMirrored waterMirroredBoats(float3 at, float3 way, float3 arriving) {
    WaterMirrored seen;
    seen.light = float3(0.0);
    seen.hidden = 0.0;
    seen.away = 1.0e6;
    const float count = material.counts.y;
    if (count > 0.5) {
        waterMirrorBoat(
            seen, material.mirror0, material.mirror0Colour.rgb, material.mirror0Sail0, material.mirror0Sail1, at, way,
            arriving);
    }
    if (count > 1.5) {
        waterMirrorBoat(
            seen, material.mirror1, material.mirror1Colour.rgb, material.mirror1Sail0, material.mirror1Sail1, at, way,
            arriving);
    }
    if (count > 2.5) {
        waterMirrorBoat(
            seen, material.mirror2, material.mirror2Colour.rgb, material.mirror2Sail0, material.mirror2Sail1, at, way,
            arriving);
    }
    if (count > 3.5) {
        waterMirrorBoat(
            seen, material.mirror3, material.mirror3Colour.rgb, material.mirror3Sail0, material.mirror3Sail1, at, way,
            arriving);
    }
    return seen;
}

/// How much more light the water mirrors into the eye than on average (GGX, with Hammon's shadowing).
float waterHighlight(float roughness, float normalDotLight, float normalDotView, float normalDotHalf) {
    const float alpha = roughness * roughness;
    const float width = normalDotHalf * normalDotHalf * (alpha * alpha - 1.0) + 1.0;
    const float shadowed = lerp(2.0 * normalDotLight * normalDotView, normalDotLight + normalDotView, alpha);
    return alpha * alpha / (JUNK_PI * width * width) * 0.5 / max(shadowed, 1.0e-4);
}

[shader("fragment")]
float4 fragmentMain(WaterVaryings input) : SV_Target0 {
    const float3 at = input.worldPosition;
    if (waterIsKeptOut(at)) {
        discard;
    }
    const float3 toEye = junkFrame.cameraPosition.xyz - at;
    const float distance = length(toEye);
    const float3 toView = toEye / distance;
    const float pixel = length(fwidth(at.xz));
    const float time = material.weather.z;
    const float2 drift = material.weather.xy * (0.06 * time);

    const float3 waves = waterWaves(at.xz, 2.0 * pixel);
    float2 slope = waves.yz;
    const float2 near = at.xz * 0.43 - drift * 0.31;
    const float4 small = ripples.Sample(repeating, near + float2(0.013, -0.019) * time);
    float2 rippled = (small.xy - 128.0 / 255.0) * 2.0;
#ifndef WATER_LEAN
    const float2 turned = float2(at.x * 0.80 - at.z * 0.60, at.x * 0.60 + at.z * 0.80) * 0.137 - drift * 0.09;
    const float4 large = ripples.Sample(repeating, turned);
    const float2 other = (large.xy - 128.0 / 255.0) * 2.0;
    rippled = 0.62 * rippled + 0.75 * float2(other.x * 0.80 + other.y * 0.60, other.y * 0.80 - other.x * 0.60);
#endif
    slope += rippled * material.deep.w;

    float foam = 0.0;
    float swollen = 0.0;
    const float share = waterWakeShare(at.xz);
    if (share > 0.0) {
        const float2 place = at.xz / material.window.z;
        const float step = WAKE_CELL / material.window.z;
        const float2 own = wakes.SampleLevel(repeating, place, 0.0).rg;
        const float left = waterWakeHeight(wakes.SampleLevel(repeating, place - float2(step, 0.0), 0.0).r);
        const float right = waterWakeHeight(wakes.SampleLevel(repeating, place + float2(step, 0.0), 0.0).r);
        const float below = waterWakeHeight(wakes.SampleLevel(repeating, place - float2(0.0, step), 0.0).r);
        const float above = waterWakeHeight(wakes.SampleLevel(repeating, place + float2(0.0, step), 0.0).r);
        slope += float2(right - left, above - below) * (share * 0.5 / WAKE_CELL);
        swollen = waterWakeHeight(own.r) * share;
        const float amount = own.g * share;
        if (amount > 0.004) {
            const float pattern = 0.5 * small.a + 0.5 * ripples.Sample(repeating, at.xz * 0.97 + 0.31).a;
            foam = smoothstep(0.0, 0.42, amount * 1.35 - pattern * 0.85) * saturate(amount * 6.0);
        }
    }
    const float3 normal = normalize(float3(-slope.x, 1.0, -slope.y));
    const float normalDotView = max(dot(normal, toView), 0.02);
    const float roughness = saturate(0.07 + 0.55 * material.deep.w * saturate(pixel * 1.5) + 0.05 * foam);

    float3 way = reflect(-toView, normal);
    way = normalize(float3(way.x, max(abs(way.y), LEVEL), way.z));
    const float hidden = waterMirroredBoxes(at, way);
    const float3 around = junkReflectedRadiance(way, roughness);
    const float3 shade = junkAmbientLight(float3(way.x, 0.35, way.z)) * 0.16;
    const float mirrors = junkEnvironmentBrdf(float3(0.02), roughness, normalDotView).x;

    float3 entering = junkAmbientLight(float3(0.0, 1.0, 0.0));
    float3 lit = junkAmbientLight(normalize(float3(-way.x, 0.6, -way.z)));
    float3 shining = float3(0.0);
    float3 glitter = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight lamp = junkFrame.lights[index];
        float3 toLight;
        float3 arriving = junkIncidentLight(lamp, at, toLight);
        lit += arriving * (saturate(dot(toLight, normalize(float3(-way.x, 0.35, -way.z)))) / JUNK_PI);
        const float normalDotLight = saturate(dot(normal, toLight));
        if (normalDotLight > 0.0) {
            arriving *= junkLightShadow(lamp, at + float3(slope.x, 0.0, slope.y) * SHADOW_SWAY, float3(0.0, 1.0, 0.0));
            entering += arriving * (toLight.y / JUNK_PI);
            const float through = saturate(dot(-toView, normalize(toLight + float3(0.0, -0.25, 0.0))));
            shining += arriving * (through * through * through / JUNK_PI);
            const float normalDotHalf = saturate(dot(normal, normalize(toLight + toView)));
            const float fresnel = 0.02 + 0.98 * pow(1.0 - saturate(dot(toView, normalize(toLight + toView))), 5.0);
            glitter += arriving * (normalDotLight * fresnel *
                                   waterHighlight(max(roughness, 0.12), normalDotLight, normalDotView, normalDotHalf));
        }
    }
    const float crest = saturate(0.5 + (waves.x + 2.0 * swollen) / max(material.crests.w, 0.05));
    const float3 body = material.deep.rgb * entering + material.crests.rgb * (entering * 0.10 + shining * 1.6) * crest;
    const WaterMirrored boats = waterMirroredBoats(at, way, lit);
    const float3 mirrored = lerp(around, shade, hidden * 0.85) * (1.0 - boats.hidden) + boats.light;
    float3 colour = lerp(body, mirrored, mirrors) + glitter * (1.0 - max(hidden, boats.hidden));
    colour = lerp(colour, entering * (0.62 + 0.25 * small.b), foam * 0.92);

    const float halfway = material.counts.z;
    const float haze = halfway > 0.0 ? 1.0 - exp2(-distance / halfway) : smoothstep(90.0, 400.0, distance) * 0.75;
    if (haze > 0.0) {
        const float3 level = normalize(float3(-toView.x, LEVEL, -toView.z));
        colour = lerp(colour, junkReflectedRadiance(level, BACKDROP_BLUR), haze);
    }
    return junkOutputColor(max(colour, float3(0.0)), 1.0);
}
