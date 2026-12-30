/// \file
/// The ground a vehicle stands on and what is around it: a floor with its shadow and its blurred mirror image, which
/// turns into the light from around in the distance.

#include "Junk/Render/Material.slang"
#include "Junk/Render/DynamicOcclusion.slang"
#include "Junk/Render/ReflectionProbes.slang"
#include "Junk/Render/Shadows.slang"
#include "Airfield.slang"
#include "GroundNoise.slang"

struct ShowroomMaterial {
    /// rgb: the colour of the floor. w: its roughness.
    float4 floor;
    /// x: how much the floor varies. y: how wet it is. z: the distance at which it has become part of what is around.
    /// w: the `Setting`.
    float4 nature;
    /// x: how bright the hills and the woods in the distance are, or 0 where there are none. y: how high the hills are at
    /// most, as a sine. z: the `Ground`. w: how much larger than its mesh the place is.
    float4 shore;
};

[[vk::binding(0, 2)]]
ConstantBuffer<ShowroomMaterial> material;

/// The values of `Ground`.
static const float GROUND_WATER = 1.0;
static const float GROUND_AIRFIELD = 2.0;
static const float GROUND_LAKE = 3.0;
/// How much higher the land by a lake is drawn for each metre to it, and at most for each metre the camera is up, so that
/// the water does not show through it, and how far away what is below the water takes over.
static const float RISES_WITH_DISTANCE = 0.0008;
static const float RISES_WITH_HEIGHT = 0.03;
static const float LAND_REACH = 3400.0;
/// The same as in Showroom.h.
static const float COUNTRY_HAZE = 7600.0;
/// How blurred what is around is, as things far behind a vehicle are in a photograph.
static const float BACKDROP_BLUR = 0.10;
/// How far away boxes on the floor still count, in metres.
static const float BOXES_REACH = 250.0;
/// The lowest direction, as a sine, in which what is around shows none of the ground.
static const float HORIZON = 0.022;

struct ShowroomVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    /// 1 on the floor and 0 on the dome.
    [[vk::location(1)]] float isFloor;
    /// Where in its mesh it is, from the middle of the place.
    [[vk::location(2)]] float3 fromMiddle;
};

struct ShowroomVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
};

[shader("vertex")]
ShowroomVaryings vertexMain(
    ShowroomVertex input,
    [[vk::location(JUNK_LOCATION_INSTANCE_MODEL0)]] JunkInstance instance) {
    ShowroomVaryings output;
    output.worldPosition = junkInstanceWorldPosition(instance, input.position);
    output.isFloor = input.normal.y;
    if (material.shore.z == GROUND_LAKE && input.normal.y > 0.5 && output.worldPosition.y > 0.0) {
        const float away = length(output.worldPosition.xz - junkFrame.cameraPosition.xz);
        output.worldPosition.y +=
            min(RISES_WITH_DISTANCE * away, RISES_WITH_HEIGHT * max(junkFrame.cameraPosition.y, 0.0));
    }
    output.fromMiddle = input.position;
    output.position = junkClipPosition(output.worldPosition);
    return output;
}

/// How far the edge from `start` to `end`, both seen from a place on the floor, goes around that place, weighted by the
/// cosine to straight up. The angle between them over its sine is a fit that is within 0.001 of it.
float edgeAround(float3 start, float3 end) {
    const float3 from = normalize(start);
    const float3 to = normalize(end);
    const float cosine = dot(from, to);
    const float size = abs(cosine);
    const float fit = (0.8543985 + (0.4965155 + 0.0145206 * size) * size) / (3.4175940 + (4.1616724 + size) * size);
    const float ratio = cosine > 0.0 ? fit : 0.5 / sqrt(max(1.0 - cosine * cosine, 1.0e-7)) - fit;
    return (from.z * to.x - from.x * to.z) * ratio;
}

/// The share of the light from the whole sky that the boxes standing on the floor leave at `position`, which is as
/// `junkDynamicOcclusion` has it for a floor and for boxes that stand upright. Seen from the floor, a box has the
/// upper edges of the sides that face the place and the lower ones of the others for its outline, and what is upright
/// in between adds nothing.
float openAmongBoxes(float3 position) {
    float open = 1.0;
    const uint count = min(junkFrame.occluderCount, JUNK_MAX_OCCLUDERS);
    for (uint index = 0; index < count; ++index) {
        const JunkOccluder box = junkFrame.occluders[index];
        const float fade = junkOccluderFade(box, position);
        if (fade > 0.0) {
            const float3 middle = box.centerRange.xyz - position;
            const float2 side = box.axis0Radius.xz;
            const float2 ahead = box.axis2Softness.xz;
            const float tall = abs(box.axis0Radius.y) + abs(box.axis1Strength.y) + abs(box.axis2Softness.y);
            const float low = max(middle.y - tall, 0.0);
            const float high = max(middle.y + tall, 0.0);
            const float2 leftFront = middle.xz + side + ahead;
            const float2 rightFront = middle.xz - side + ahead;
            const float2 rightBack = middle.xz - side - ahead;
            const float2 leftBack = middle.xz + side - ahead;
            const float across = dot(middle.xz, side) / dot(side, side);
            const float along = dot(middle.xz, ahead) / dot(ahead, ahead);
            const float front = along < -1.0 ? high : low;
            const float back = along > 1.0 ? high : low;
            const float left = across < -1.0 ? high : low;
            const float right = across > 1.0 ? high : low;
            const float around =
                edgeAround(float3(leftFront.x, front, leftFront.y), float3(rightFront.x, front, rightFront.y)) +
                edgeAround(float3(rightFront.x, right, rightFront.y), float3(rightBack.x, right, rightBack.y)) +
                edgeAround(float3(rightBack.x, back, rightBack.y), float3(leftBack.x, back, leftBack.y)) +
                edgeAround(float3(leftBack.x, left, leftBack.y), float3(leftFront.x, left, leftFront.y));
            open *= 1.0 - box.axis1Strength.w * fade * saturate(abs(around));
        }
    }
    return open;
}

/// How much of what the floor mirrors towards `way` the boxes on it hide, blurred by `roughness`.
float mirroredBoxes(float3 position, float3 way, float roughness) {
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
        const float blur = 0.10 + (0.6 + 1.6 * roughness) * roughness * (enter + 0.4);
        hidden = max(hidden, smoothstep(-blur, blur, leave - enter) * smoothstep(-0.2, 0.1, leave));
    }
    return hidden;
}

/// White lines along the road at both sides, worn thin in places.
float roadLines(float2 at) {
    const float line = 1.0 - smoothstep(0.055, 0.075, abs(abs(at.x) - 1.95));
    const float dash = smoothstep(0.02, 0.05, abs(frac(at.y / 6.0) - 0.5) - 0.18);
    if (line * dash <= 0.0) {
        return 0.0;
    }
    const float worn = smoothstep(0.25, 0.55, floorNoise(at * 14.0) * 0.6 + floorNoise(at * 51.0) * 0.4);
    return line * dash * worn;
}

/// How much cloud is at `at`, from 0 to 1.
float cloudAt(float2 at) {
    return floorNoise(at) * 0.46 + floorNoise(at * 2.13 + 7.0) * 0.27 + floorNoise(at * 4.61 + 3.0) * 0.16 +
           floorNoise(at * 10.3) * 0.11;
}

float shoreHash(int x, int y) {
    uint mixed = (uint(x) * 0x9E3779B1u) ^ (uint(y) * 0x85EBCA77u);
    mixed = (mixed ^ (mixed >> 15u)) * 0xC2B2AE3Du;
    return float((mixed ^ (mixed >> 13u)) & 0xFFFFu) / 65535.0;
}

/// Smooth noise around a circle with `cells` cells, as `surroundingLight` has it.
float shoreNoise(float turn, int cells, int row) {
    const float at = turn * float(cells);
    const float cell = floor(at);
    const int first = int(cell) % cells;
    const float part = at - cell;
    return lerp(shoreHash(first, row), shoreHash((first + 1) % cells, row), part * part * (3.0 - 2.0 * part));
}

float skyline(float turn, int rows, float height) {
    return height * (0.45 + 0.55 * shoreNoise(turn, rows, 1) + 0.18 * shoreNoise(turn, 5 * rows, 9));
}

/// The light of the stars towards `along`.
float3 stars(float3 along) {
    const float2 at = along.xz / (1.0 + along.y) * 190.0;
    const float2 cell = floor(at);
    const float chance = floorHash(cell + 300.0);
    if (chance < 0.975) {
        return float3(0.0);
    }
    const float2 middle = cell + 0.2 + 0.6 * float2(floorHash(cell + 411.0), floorHash(cell + 527.0));
    const float wide = max(0.05, 0.42 * length(fwidth(along)) * 190.0);
    const float2 from = (at - middle) / wide;
    const float bright = pow((chance - 0.975) / 0.025, 5.0) * 1.1 + 0.05;
    return float3(0.85, 0.92, 1.0) * (exp(-dot(from, from)) * bright * smoothstep(0.02, 0.30, along.y));
}

/// How far inland `at` is from the shore of the lake around the origin and those like it, less than 0 on the water. The
/// same as `shoreAt` in Showroom.h.
float inlandAt(float2 at) {
    const float2 from = at - AIRFIELD_PERIOD * round(at / AIRFIELD_PERIOD);
    const float turn = atan2(from.x, from.y);
    const float shore = 2150.0 + 430.0 * sin(2.0 * turn + 0.6) + 270.0 * sin(3.0 * turn + 2.1) +
                        115.0 * sin(5.0 * turn + 4.0) + 46.0 * sin(11.0 * turn) + 17.0 * sin(23.0 * turn + 1.0);
    return length(from) - shore;
}

/// Lays the woods at the shore of a lake and the hills behind them, or only hills around other places, over `sky`. `out`
/// is where they are, from the middle of the place.
float3 withShore(float3 sky, float3 out) {
    const float up = normalize(out).y;
    const float highest = 0.13;
    if (up > highest) {
        return sky;
    }
    const float turn = (atan2(out.x, out.z) / JUNK_PI + 1.0) * 0.5;
    const float pixel = max(fwidth(up), 1.0e-5);
    const float3 hills = float3(0.41, 0.53, 0.66) * material.shore.x;
    const float slope = skyline(turn, 9, material.shore.y) + 0.0016 * shoreNoise(turn, 600, 4);
    float3 colour = lerp(sky, lerp(hills, sky, 0.25), smoothstep(-pixel, pixel, slope - up));
    if (material.shore.z == GROUND_AIRFIELD) {
        return colour;
    }
    const bool isFar = material.shore.z == GROUND_LAKE;
    const float sunk = isFar ? max(junkFrame.cameraPosition.y, 0.0) / 2200.0 : 0.0;
    const float crowns = shoreNoise(turn, 520, 21);
    const float twigs = shoreNoise(turn, 2100, 33);
    const float woods = (skyline(turn, 40, 0.045) * (0.80 + 0.26 * crowns) + 0.0016 * twigs) * (isFar ? 0.26 : 1.0) - sunk;
    if (woods <= 0.0) {
        return colour;
    }
    const float rise = up / max(woods, 1.0e-3);
    const float sunny = saturate(0.30 + 0.9 * (shoreNoise(turn + 0.0009 * rise, 520, 21) - 0.5) + 0.55 * rise);
    const float leaves = 0.75 + 0.5 * floorNoise(float2(turn * 2600.0, up * 700.0));
    const float3 green = lerp(float3(0.030, 0.052, 0.032), float3(0.110, 0.150, 0.062), sunny * leaves);
    float3 trees = lerp(green * material.shore.x * 1.25, hills, 0.24);
    const float reeds = isFar ? 0.0 : 1.0 - smoothstep(0.0022, 0.0034, up + 0.0010 * twigs);
    trees = lerp(trees, float3(0.30, 0.29, 0.20) * material.shore.x, 0.65 * reeds);
    trees = isFar ? lerp(trees, sky, 0.22) : trees;
    return lerp(colour, trees, smoothstep(-pixel, pixel, woods - up));
}

/// The sky above the airfield towards `along`, with a layer of clouds.
float3 airfieldSky(float3 along) {
    const float up = max(along.y, 0.0);
    const float3 haze = float3(0.62, 0.74, 0.88);
    const float3 zenith = float3(0.13, 0.27, 0.56);
    float3 sky = lerp(haze, zenith, pow(min(up * 1.15, 1.0), 0.55));
    const float seen = smoothstep(0.015, 0.16, up);
    if (seen > 0.0) {
        const float2 at = along.xz / (up + 0.055) * 1.7;
        const float cover = cloudAt(at);
        const float thick = cloudAt(at + float2(0.10, 0.16));
        const float shape = smoothstep(0.50, 0.66, cover);
        const float shade = saturate(0.5 + 2.6 * (cover - thick) + 0.6 * (0.66 - cover));
        const float3 cloud = lerp(float3(0.56, 0.62, 0.70), float3(1.12, 1.10, 1.06), shade);
        sky = lerp(sky, lerp(haze, cloud, smoothstep(0.03, 0.30, up)), shape * seen * 0.92);
    }
    return sky * material.shore.x;
}

[shader("fragment")]
float4 fragmentMain(ShowroomVaryings input) : SV_Target0 {
    const float3 along = normalize(input.worldPosition - junkFrame.cameraPosition.xyz);
    const float grain = (floorHash(input.position.xy) - 0.5) * 0.008;
    const float3 level = float3(along.x, max(along.y, HORIZON), along.z);
    const float2 at = input.worldPosition.xz;
    const float2 pixel = max(fwidth(at), float2(1.0e-4));
    const float fineness = saturate(1.4 - 60.0 * length(pixel));
    const bool isLake = material.shore.z == GROUND_LAKE;
    const bool isCountry = isLake || material.shore.z == GROUND_AIRFIELD;
    const bool isAbove = input.worldPosition.y > 0.0;
    const float distance = length(input.worldPosition - junkFrame.cameraPosition.xyz);
    float around = 1.0;
    if (input.isFloor > 0.5 && material.shore.z != GROUND_WATER) {
        const float outwards = length(input.fromMiddle.xz) * material.shore.w / material.nature.z;
        around = isCountry ? max(1.0 - exp2(-distance / COUNTRY_HAZE), smoothstep(0.70, 1.0, outwards))
                            : smoothstep(0.25, 1.0, outwards);
    }
    const float inland = isLake && input.isFloor > 0.5 ? inlandAt(at) : 0.0;
    if (isLake && input.isFloor > 0.5 && isAbove && (inland < 0.0 || distance > LAND_REACH)) {
        discard;
    }
    float3 colour = float3(0.0);
    if (around > 0.0) {
        const bool isSunny = material.shore.x > 0.0;
        colour = isCountry && isSunny ? airfieldSky(along) : junkReflectedRadiance(normalize(level), BACKDROP_BLUR);
        if (isCountry && !isSunny && input.isFloor < 0.5) {
            colour += stars(along);
        } else if (isCountry && isSunny && input.isFloor < 0.5) {
            colour = withShore(colour, input.fromMiddle);
        } else if (isSunny && input.isFloor < 0.5) {
            const float3 above = normalize(float3(along.x, max(along.y, 0.13), along.z));
            const float3 sky = junkReflectedRadiance(above, BACKDROP_BLUR);
            colour = withShore(lerp(sky, colour, smoothstep(0.13, 0.20, along.y)), input.fromMiddle);
        }
    }
    if (isLake && input.isFloor > 0.5 && inland < 0.0) {
        float3 entering = junkAmbientLight(float3(0.0, 1.0, 0.0));
        for (uint index = 0; index < junkFrame.lightCount; ++index) {
            float3 toLight;
            const float3 arriving = junkIncidentLight(junkFrame.lights[index], input.worldPosition, toLight);
            entering += arriving * (saturate(toLight.y) / JUNK_PI);
        }
        const float3 mirrored = junkReflectedRadiance(reflect(along, float3(0.0, 1.0, 0.0)), material.floor.w);
        const float mirrors = junkEnvironmentBrdf(float3(0.02), material.floor.w, max(-along.y, 0.02)).x;
        const float3 haze = junkReflectedRadiance(normalize(level), BACKDROP_BLUR);
        colour = lerp(haze, colour, smoothstep(LAND_REACH, 3.0 * LAND_REACH, distance));
        colour = lerp(lerp(material.floor.rgb * entering, mirrored, mirrors), colour, around);
    } else if (around < 1.0) {
        const float coarse = floorNoise(at * 0.45) * 0.5 + floorNoise(at * 1.7) * 0.3 + floorNoise(at * 6.0) * 0.2;
        float fine = 0.5;
        if (fineness > 0.0) {
            fine = lerp(0.5, floorNoise(at * 95.0) * 0.6 + floorNoise(at * 41.0) * 0.4, fineness);
        }
        const float varied = 1.0 + material.nature.x * ((coarse - 0.5) * 0.7 + (fine - 0.5) * 1.1);
        float3 albedo = material.floor.rgb * varied;
        float dry = material.floor.w;
        float3 glow = float3(0.0);
        const bool isRoad = material.nature.w > 0.5 && !isCountry;
        if (isCountry) {
            const bool isNight = material.nature.w > 1.5;
            AirfieldGround ground;
            if (isLake) {
                ground = countryAt(at, pixel, isNight);
                const float beach = smoothstep(16.0, 5.0, inland + 7.0 * floorNoise(at * 0.05));
                const float wet = smoothstep(4.0, 0.5, inland);
                ground.albedo = lerp(ground.albedo, float3(0.34, 0.29, 0.20) * (1.0 - 0.45 * wet), beach);
            } else {
                ground = airfieldAt(at, pixel, isNight);
            }
            albedo = ground.albedo;
            dry = ground.roughness;
            glow = ground.glow;
        } else if (isRoad) {
            albedo = lerp(albedo, float3(0.52, 0.51, 0.48), roadLines(at) * 0.85);
        }
        const float puddle = material.nature.y * smoothstep(0.44, 0.60, coarse);
        const float damp = material.nature.y * 0.55;
        const float roughness = lerp(lerp(dry, 0.24, damp), 0.045, puddle);
        albedo *= 1.0 - 0.55 * max(damp, puddle);
        const float3 normal = float3(0.0, 1.0, 0.0);
        float3 light = float3(0.0);
        for (uint index = 0; index < junkFrame.lightCount; ++index) {
            const JunkLight lamp = junkFrame.lights[index];
            float3 toLight;
            const float3 incident = junkIncidentLight(lamp, input.worldPosition, toLight);
            const float cosine = saturate(dot(normal, toLight));
            light += incident * (cosine / JUNK_PI * junkLightShadow(lamp, input.worldPosition, normal));
        }
        const bool isBeside = distance < BOXES_REACH;
        const float open = isBeside ? openAmongBoxes(input.worldPosition) : 1.0;
        const float3 diffuse = albedo * (light + junkAmbientLight(normal) * open);
        const float normalDotView = max(dot(normal, -along), 1.0e-3);
        const float3 way = reflect(along, normal);
        const float hidden = isBeside ? mirroredBoxes(input.worldPosition, way, roughness) : 0.0;
        const float3 mirrored = junkReflectedRadiance(way, roughness) *
                                junkEnvironmentBrdf(float3(0.04), roughness, normalDotView) * (1.0 - 0.80 * hidden);
        colour = lerp(diffuse + mirrored + glow, colour, around);
    }
    return junkOutputColor(max(colour * (1.0 + grain), float3(0.0)), 1.0);
}
