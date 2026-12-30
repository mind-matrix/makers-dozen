/// \file
/// The ground of an airfield and of the country around it, as it is seen from the cockpit and from high above: a runway
/// along z with its markings and lamps, a taxiway, an apron with a place for helicopters, and fields, roads, woods and
/// villages without an end, which repeat every `AIRFIELD_PERIOD` metres.

#pragma once

#include "GroundNoise.slang"

static const float AIRFIELD_PERIOD = 16384.0;
/// The middle of the runway, and half its width and its length.
static const float2 RUNWAY = float2(0.0, 1290.0);
static const float2 RUNWAY_HALF = float2(22.5, 1350.0);
static const float2 TAXIWAY = float2(106.5, 1290.0);
static const float2 TAXIWAY_HALF = float2(11.5, 1350.0);
/// The ways between the runway and the taxiway: where the first one is, how far apart they are, and half their width.
static const float LINK_FIRST = -40.0;
static const float LINK_SPACING = 890.0;
static const float LINK_HALF = 10.0;
static const float2 APRON = float2(225.0, 330.0);
static const float2 APRON_HALF = float2(107.0, 300.0);
static const float2 HELIPAD = float2(160.0, 90.0);
/// The mown grass around all of it.
static const float2 LAWN = float2(110.0, 1290.0);
static const float2 LAWN_HALF = float2(420.0, 1800.0);
/// The width of a row of fields, that of a wood, and that of a parish, whose middle may have a village. Each fits the
/// period.
static const float FIELD = 341.333333;
static const float WOOD = 1024.0;
static const float PARISH = 2048.0;

struct AirfieldGround {
    float3 albedo;
    float roughness;
    /// The light of the lamps on the ground.
    float3 glow;
};

/// The share of a pixel `pixel` wide that a stripe `half` wide to each side covers, whose middle is `away` away.
float stripe(float away, float half, float pixel) {
    return saturate((min(away + 0.5 * pixel, half) - max(away - 0.5 * pixel, -half)) / pixel);
}

/// The same for one stripe every `spacing` metres.
float stripes(float away, float spacing, float half, float pixel) {
    const float nearest = away - spacing * round(away / spacing);
    return lerp(stripe(nearest, half, pixel), 2.0 * half / spacing, saturate(2.0 * pixel / spacing - 0.5));
}

float patch(float2 away, float2 half, float2 pixel) {
    return stripe(away.x, half.x, pixel.x) * stripe(away.y, half.y, pixel.y);
}

/// A digit 14 m high of the strokes `strokes`: from bit 0 on the top, the upper and the lower right, the bottom, the
/// lower and the upper left, and the middle one.
float digit(float2 at, uint strokes, float2 pixel) {
    float paint = 0.0;
    if (abs(at.x) < 4.0 && abs(at.y - 7.0) < 9.0) {
        const float2 level = float2(2.4, 0.75);
        const float2 upright = float2(0.55, 3.9);
        paint = max(paint, (strokes & 1u) != 0u ? patch(at - float2(0.0, 13.3), level, pixel) : 0.0);
        paint = max(paint, (strokes & 2u) != 0u ? patch(at - float2(1.85, 10.2), upright, pixel) : 0.0);
        paint = max(paint, (strokes & 4u) != 0u ? patch(at - float2(1.85, 3.8), upright, pixel) : 0.0);
        paint = max(paint, (strokes & 8u) != 0u ? patch(at - float2(0.0, 0.7), level, pixel) : 0.0);
        paint = max(paint, (strokes & 16u) != 0u ? patch(at - float2(-1.85, 3.8), upright, pixel) : 0.0);
        paint = max(paint, (strokes & 32u) != 0u ? patch(at - float2(-1.85, 10.2), upright, pixel) : 0.0);
        paint = max(paint, (strokes & 64u) != 0u ? patch(at - float2(0.0, 7.0), level, pixel) : 0.0);
    }
    return paint;
}

/// How much white paint is at `at` on the runway, seen from its middle.
float runwayPaint(float2 at, float2 pixel) {
    const float away = abs(at.x);
    const float end = RUNWAY_HALF.y - abs(at.y);
    float paint = stripe(away - 21.4, 0.45, pixel.x);
    paint = max(paint, stripe(at.x, 0.45, pixel.x) * stripes(end - 205.0, 50.0, 15.0, pixel.y) * saturate(end - 188.0));
    paint = max(
        paint,
        stripe(end - 113.0, 15.0, pixel.y) * stripes(away - 2.7, 3.4, 0.9, pixel.x) * stripe(away - 11.2, 9.4, pixel.x));
    paint = max(paint, patch(float2(away - 12.5, end - 430.0), float2(4.0, 25.0), pixel));
    paint = max(
        paint,
        stripe(end - 270.0, 11.0, pixel.y) * stripes(away - 9.0, 3.0, 0.9, pixel.x) * stripe(away - 9.0, 4.2, pixel.x));
    paint = max(
        paint,
        stripe(end - 590.0, 11.0, pixel.y) * stripes(away - 9.0, 3.0, 0.9, pixel.x) * stripe(away - 10.5, 2.7, pixel.x));
    const bool isNear = at.y < 0.0;
    const float2 read = float2(isNear ? -at.x : at.x, end - 142.0);
    paint = max(paint, digit(read + float2(3.6, 0.0), isNear ? 79u : 6u, pixel));
    return max(paint, digit(read - float2(3.6, 0.0), isNear ? 125u : 127u, pixel));
}

/// Smooth noise with `cells` cells to a period.
float tiledNoise(float2 at, float cells) {
    const float2 place = at / AIRFIELD_PERIOD * cells;
    const float2 cell = floor(place);
    const float2 part = place - cell;
    const float2 blend = part * part * (3.0 - 2.0 * part);
    const float2 first = cell - cells * floor(cell / cells);
    const float2 next = cell + 1.0 - cells * floor((cell + 1.0) / cells);
    return lerp(
        lerp(floorHash(first), floorHash(float2(next.x, first.y)), blend.x),
        lerp(floorHash(float2(first.x, next.y)), floorHash(next), blend.x),
        blend.y);
}

float3 cropColour(float kind) {
    if (kind < 0.30) {
        return float3(0.075, 0.118, 0.032);
    }
    if (kind < 0.48) {
        return float3(0.100, 0.140, 0.040);
    }
    if (kind < 0.62) {
        return float3(0.050, 0.092, 0.028);
    }
    if (kind < 0.76) {
        return float3(0.235, 0.190, 0.085);
    }
    if (kind < 0.87) {
        return float3(0.110, 0.075, 0.046);
    }
    return kind < 0.95 ? float3(0.185, 0.155, 0.080) : float3(0.290, 0.260, 0.035);
}

/// The tops of trees that stand close to each other, of which a pixel covers `size` metres.
float3 treetops(float2 at, float size) {
    const float spacing = 9.0;
    const float2 place = at / spacing;
    const float2 cell = floor(place);
    float nearest = 2.0;
    float2 out = float2(0.0);
    float kind = 0.5;
    const float blur = saturate(size / spacing * 1.6 - 0.4);
    if (blur < 1.0) {
        for (int row = -1; row <= 1; ++row) {
            for (int column = -1; column <= 1; ++column) {
                const float2 other = cell + float2(float(column), float(row));
                const float2 stem = other + 0.2 + 0.6 * float2(floorHash(other), floorHash(other + 57.0));
                const float2 from = place - stem;
                const float away = length(from) * (0.85 + 0.4 * floorHash(other + 23.0));
                if (away < nearest) {
                    nearest = away;
                    out = from;
                    kind = floorHash(other + 91.0);
                }
            }
        }
    }
    const float shaded = saturate(1.05 - 0.85 * nearest * nearest) * (0.80 + 0.45 * dot(out, float2(0.60, 0.55)));
    const float light = lerp(shaded, 0.52, blur);
    const float region = floorNoise(at * 0.006);
    const float3 green = lerp(float3(0.036, 0.062, 0.022), float3(0.066, 0.086, 0.026), lerp(kind, 0.5, blur) * 0.6 + 0.4 * region);
    return green * (0.25 + 1.15 * light);
}

/// The country around the airfield.
AirfieldGround countryAt(float2 at, float2 pixel, bool isNight) {
    const float size = max(pixel.x, pixel.y);
    const float2 bent = at + (float2(tiledNoise(at, 24.0), tiledNoise(at + 5000.0, 24.0)) - 0.5) * 260.0;
    const float rows = AIRFIELD_PERIOD / FIELD;
    const float row = floor(bent.y / FIELD);
    const float rowId = row - rows * floor(row / rows);
    const float shifted = bent.x + FIELD * floorHash(float2(rowId, 3.0));
    const float column = floor(shifted / FIELD);
    const float columnId = column - rows * floor(column / rows);
    const float2 inside = float2(shifted, bent.y) - float2(column, row) * FIELD;
    const float chance = floorHash(float2(columnId + 7.0, rowId));
    const float cut = FIELD * (0.32 + 0.36 * floorHash(float2(columnId, rowId + 11.0)));
    const bool isSplit = chance > 0.35;
    const bool splitsAcross = chance > 0.68;
    const float along = splitsAcross ? inside.y : inside.x;
    const float part = isSplit && along > cut ? 1.0 : 0.0;
    const float kind = floorHash(float2(columnId * 2.0 + part, rowId + 23.0));
    float edge = min(min(inside.x, FIELD - inside.x), min(inside.y, FIELD - inside.y));
    edge = isSplit ? min(edge, abs(along - cut)) : edge;

    const float mottled = floorNoise(at * 0.021) * 0.6 + floorNoise(at * 0.11) * 0.4;
    float3 albedo = cropColour(kind) * (0.78 + 0.44 * mottled);
    const float drills = floorHash(float2(columnId, rowId + 31.0)) > 0.5 ? inside.x : inside.y;
    albedo *= 1.0 - 0.16 * stripes(drills, 18.0, 0.9, size);
    const float hedge = stripe(edge, 2.2 + 1.8 * floorNoise(at * 0.09), size) * step(0.22, floorNoise(at * 0.013));
    albedo = lerp(albedo, float3(0.030, 0.050, 0.018), hedge);

    const float wooded = tiledNoise(at + 900.0, AIRFIELD_PERIOD / WOOD) * 0.8 + tiledNoise(at, 90.0) * 0.2 +
                         0.05 * floorNoise(at * 0.03);
    const float wood = smoothstep(0.700, 0.706 + 0.0004 * size, wooded);
    if (wood > 0.0) {
        albedo = lerp(albedo, treetops(at, size), wood);
    }

    const float2 parish = at / PARISH;
    const float2 centre = round(parish);
    const float parishes = AIRFIELD_PERIOD / PARISH;
    const float2 parishId = centre - parishes * floor(centre / parishes);
    const float lane = min(
        abs(bent.x - PARISH * round(bent.x / PARISH)), abs(bent.y - FIELD * 6.0 * round(bent.y / (FIELD * 6.0))));
    const float2 fromCentre = bent - PARISH * round(bent / PARISH);
    const float settled = floorHash(parishId + 41.0) > 0.45
                              ? saturate(1.15 - length(fromCentre * float2(1.0, 0.8)) / (190.0 + 150.0 * floorHash(parishId + 5.0)))
                              : 0.0;
    float3 glow = float3(0.0);
    if (settled > 0.0) {
        const float2 plot = floor(at / 27.0);
        const float2 yard = at - (plot + 0.5) * 27.0;
        const float house = floorHash(plot + 0.5);
        if (house < 0.35 + settled) {
            const float2 half = floorHash(plot + 9.5) > 0.5 ? float2(4.4, 7.2) : float2(7.0, 4.6);
            const float2 off = yard - (float2(floorHash(plot + 3.5), floorHash(plot + 6.5)) - 0.5) * 7.0;
            const float roof = patch(off, half, pixel);
            const float slope = off.x * (half.x < half.y ? 1.0 : 0.0) + off.y * (half.x < half.y ? 0.0 : 1.0);
            const float3 tiles = house < 0.45 ? float3(0.185, 0.070, 0.042) : float3(0.105, 0.095, 0.092);
            albedo = lerp(albedo, float3(0.062, 0.088, 0.032), 0.5);
            albedo = lerp(albedo, tiles * (slope > 0.0 ? 1.12 : 0.78), roof);
            if (isNight && house > 0.12) {
                glow += float3(1.0, 0.62, 0.26) * (roof * (0.35 + 2.2 * house * house));
            }
        }
    }
    const float road = stripe(lane, 3.4, size);
    albedo = lerp(albedo, float3(0.115, 0.112, 0.108), road);
    if (isNight && settled > 0.0) {
        glow += float3(1.0, 0.55, 0.20) * (road * 0.45);
    }
    AirfieldGround ground;
    ground.albedo = albedo;
    ground.roughness = 0.95;
    ground.glow = glow;
    return ground;
}

/// The light of a lamp in every place of a grid with the spacing `spacing`, at `away` from the first one.
float lampRow(float2 away, float2 spacing, float2 pixel) {
    const float2 nearest = away - spacing * round(away / spacing);
    const float2 reach = max(float2(0.30), 0.75 * pixel);
    const float2 share = nearest / reach;
    return exp(-dot(share, share)) * pow(0.09 / (reach.x * reach.y), 0.55);
}

/// What the lamps of the airfield give off at `at`.
float3 airfieldLamps(float2 at, float2 pixel) {
    const float2 from = at - RUNWAY;
    const float away = abs(from.x);
    const float end = RUNWAY_HALF.y - abs(from.y);
    float3 light = float3(0.0);
    if (away < 45.0 && end > -6.0) {
        light += float3(6.0, 5.4, 4.2) * lampRow(float2(away - 24.0, end - 30.0), float2(400.0, 60.0), pixel) * step(4.0, end);
        light += float3(3.6, 3.4, 3.0) * lampRow(float2(from.x, end - 45.0), float2(400.0, 30.0), pixel) * step(130.0, end);
        const float3 colour = from.y < 0.0 ? float3(0.4, 6.0, 1.6) : float3(6.5, 0.4, 0.2);
        light += colour * lampRow(float2(away - 1.5, end), float2(3.0, 4000.0), pixel) * step(away, 23.0);
    }
    const float beside = abs(at.x - TAXIWAY.x);
    if (beside < 20.0 && end > 0.0) {
        light += float3(0.4, 1.0, 6.0) * lampRow(float2(beside - 12.5, end - 20.0), float2(400.0, 40.0), pixel);
    }
    return light;
}

/// The ground at `at`, along x and z, of which a pixel covers `pixel` metres.
AirfieldGround airfieldAt(float2 at, float2 pixel, bool isNight) {
    const float size = max(pixel.x, pixel.y);
    const float2 lawnAway = abs(at - LAWN) - LAWN_HALF;
    AirfieldGround ground;
    if (max(lawnAway.x, lawnAway.y) > 0.0) {
        ground = countryAt(at, pixel, isNight);
        const float verge = stripe(max(lawnAway.x, lawnAway.y) - 4.0, 2.6, size);
        ground.albedo = lerp(ground.albedo, float3(0.130, 0.122, 0.110), verge);
        return ground;
    }
    const float blades = lerp(floorNoise(at * 19.0) * 0.6 + floorNoise(at * 7.0) * 0.4, 0.5, saturate(4.0 * size - 0.3));
    const float worn = floorNoise(at * 0.035) * 0.55 + floorNoise(at * 0.35) * 0.45;
    const float mown = stripes(at.x, 12.0, 3.0, size);
    ground.albedo = lerp(float3(0.066, 0.108, 0.030), float3(0.105, 0.128, 0.046), worn) * (0.55 + 0.9 * blades) *
                    (0.93 + 0.14 * mown);
    ground.roughness = 0.95;
    ground.glow = isNight ? airfieldLamps(at, pixel) : float3(0.0);

    const float2 from = at - RUNWAY;
    const float runway = patch(from, RUNWAY_HALF, pixel);
    const float taxiway = patch(at - TAXIWAY, TAXIWAY_HALF, pixel);
    const float links = stripes(at.y - LINK_FIRST, LINK_SPACING, LINK_HALF, pixel.y) *
                        stripe(at.x - 58.5, 38.0, pixel.x) * stripe(from.y, RUNWAY_HALF.y, pixel.y);
    const float apron = patch(at - APRON, APRON_HALF, pixel);
    const float paved = max(max(runway, taxiway), max(links, apron));
    if (paved <= 0.0) {
        return ground;
    }
    const float coarse = floorNoise(at * 0.45) * 0.4 + floorNoise(at * 0.08) * 0.35 + floorNoise(at * 2.7) * 0.25;
    const float fine = lerp(floorNoise(at * 61.0) * 0.6 + floorNoise(at * 29.0) * 0.4, 0.5, saturate(14.0 * size - 0.3));
    const float varied = 0.72 + 0.32 * coarse + 0.26 * fine;
    float3 paving = float3(0.082, 0.082, 0.084) * varied;
    float white = 0.0;
    float yellow = 0.0;
    if (runway > 0.0) {
        const float end = RUNWAY_HALF.y - abs(from.y);
        const float tracks = exp(-pow((abs(from.x) - 4.0) / 3.4, 2.0)) * smoothstep(150.0, 330.0, end) *
                             (1.0 - smoothstep(500.0, 850.0, end));
        paving *= 1.0 - 0.55 * tracks * (0.6 + 0.4 * floorNoise(at * float2(1.7, 0.03)));
        white = runwayPaint(from, pixel) * (0.80 + 0.20 * coarse) * (1.0 - 0.35 * tracks);
    } else {
        yellow = max(
            taxiway * stripe(at.x - TAXIWAY.x, 0.18, pixel.x),
            links * stripes(at.y - LINK_FIRST, LINK_SPACING, 0.18, pixel.y));
    }
    if (apron > 0.0) {
        const float joints = max(stripes(at.x, 7.5, 0.035, pixel.x), stripes(at.y, 7.5, 0.035, pixel.y));
        paving = float3(0.205, 0.200, 0.190) * (0.80 + 0.22 * coarse + 0.18 * fine) * (1.0 - 0.45 * joints);
        yellow = max(yellow, stripes(at.y - 220.0, 60.0, 0.18, pixel.y) * stripe(at.y - 280.0, 62.0, pixel.y) *
                                 stripe(at.x - 200.0, 82.0, pixel.x));
        const float2 pad = at - HELIPAD;
        const float around = length(pad);
        if (around < 16.0) {
            const float letter = max(
                patch(float2(abs(pad.x) - 2.1, pad.y), float2(0.55, 3.4), pixel), patch(pad, float2(2.1, 0.55), pixel));
            paving *= lerp(0.62, 1.0, smoothstep(12.4, 12.6, around));
            white = max(letter, stripe(around - 11.0, 0.35, size));
            yellow = max(yellow, stripe(around - 12.5, 0.18, size));
        }
    }
    paving = lerp(paving, float3(0.56, 0.55, 0.53), white * 0.92);
    paving = lerp(paving, float3(0.52, 0.34, 0.04), yellow * 0.9);
    ground.albedo = lerp(ground.albedo, paving, paved);
    ground.roughness = lerp(0.95, 0.82 - 0.20 * white, paved);
    return ground;
}
