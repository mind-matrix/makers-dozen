/// \file
/// Everything on a vehicle that light does not pass: paint with its clear coat, trim, tyres, rims, lamps and seats.
/// Which of them a vertex belongs to, and which vehicle an instance is, tells the colours to look up in the table.

#include "VehicleTable.slang"

/// How vehicles are scratched: a `MakersDozen::Vehicles::ScrapeMap` for each tile, below each other.
[[vk::binding(1, 2)]]
Texture2D scrapeAtlas;
[[vk::binding(2, 2)]]
SamplerState scrapeSampler;

/// The size of a tile in texels.
static const float2 TILE = float2(256.0, 128.0);
/// `MakersDozen::Vehicles::ScrapeMap::DEEPEST`.
static const float DEEPEST_SCRAPE = 0.03;

/// The values of `MakersDozen::Vehicles::Finish` that are drawn in a way of their own.
static const uint FINISH_PAINT = 0;
static const uint FINISH_TRIM = 1;
static const uint FINISH_BRIGHT = 2;
static const uint FINISH_STEEL = 3;
static const uint FINISH_GRILLE = 8;
static const uint FINISH_HEAD_LAMP = 9;
static const uint FINISH_TAIL_LAMP = 10;
static const uint FINISH_INDICATOR = 11;
static const uint FINISH_REVERSE_LAMP = 12;
static const uint FINISH_WORK_LAMP = 13;
static const uint FINISH_BEACON = 14;
static const uint FINISH_PLATE = 15;
static const uint FINISH_SEAT = 19;
static const uint FINISH_CABIN = 20;
static const uint FINISH_SCREEN = 21;
static const uint FINISH_CARGO = 22;
static const uint FINISH_DARK_GLASS = 23;
static const uint FINISH_WOOD = 26;
static const uint FINISH_SAIL = 27;

static const float3 DIRT_COLOUR = float3(0.115, 0.080, 0.050);
static const float3 PRIMER_COLOUR = float3(0.085, 0.083, 0.080);
static const float3 SCRATCHED_PRIMER = float3(0.25, 0.245, 0.235);
static const float3 BARE_METAL = float3(0.52, 0.52, 0.54);
static const float3 RUST_COLOUR = float3(0.17, 0.062, 0.022);
static const float3 AMBER = float3(1.0, 0.30, 0.02);
static const float3 RED = float3(1.0, 0.020, 0.012);
static const float3 LAMP_WHITE = float3(1.0, 0.95, 0.86);
static const float3 BEACON_BLUE = float3(0.03, 0.12, 1.0);
static const float3 CABIN_LIGHT = float3(1.0, 0.72, 0.42);
/// How deep the housing of a head lamp is, and how far behind its cover the strips of light are, in metres.
static const float LAMP_DEPTH = 0.050;
static const float STRIP_DEPTH = 0.008;
/// Half the width of those strips, in metres.
static const float STRIP_HALF = 0.0055;
/// How brightly the strips shine by day, when the lamps are off.
static const float DAY_LIGHT = 1.1;
/// The parts of a lens, against half its size: its ring, its barrel, the glass and how far behind the ring the middle
/// of the glass is.
static const float LENS_RING = 0.86;
static const float LENS_BARREL = 0.82;
static const float LENS_BALL = 1.05;
static const float LENS_BACK = 1.25;
/// How deep a reflector is, against half its size, and the shield in front of its bulb.
static const float BOWL_DEPTH = 0.70;
static const float BOWL_SHIELD = 0.20;

struct VehicleSurface {
    float3 albedo;
    float metalness;
    float roughness;
    /// How much of a clear coat lies over it.
    float coat;
    float3 normal;
    float3 emission;
    float shade;
    /// How much of the light on its other side comes through.
    float through;
};

/// How the place on a part lies in the world at a pixel.
struct PlaceFrame {
    /// The axes of the place in the world, each of length 1 and along the surface.
    float3 right;
    float3 up;
    float3 normal;
    /// How far apart two places one unit apart along each axis are, in metres.
    float2 metres;
    /// The way from the surface to the viewer: along the axes of the place and along the normal, in metres.
    float3 toView;
};

PlaceFrame placeFrame(float3 world, float2 place, float3 normal, float3 toView) {
    const float3 worldAcross = ddx(world);
    const float3 worldDown = ddy(world);
    const float2 placeAcross = ddx(place);
    const float2 placeDown = ddy(place);
    const float area = placeAcross.x * placeDown.y - placeAcross.y * placeDown.x;
    const float inverse = abs(area) > 1.0e-12 ? 1.0 / area : 0.0;
    const float3 alongX = (worldAcross * placeDown.y - worldDown * placeAcross.y) * inverse;
    const float3 alongY = (worldDown * placeAcross.x - worldAcross * placeDown.x) * inverse;
    const float3 flatX = alongX - normal * dot(alongX, normal);
    const float3 flatY = alongY - normal * dot(alongY, normal);
    PlaceFrame frame;
    frame.metres = max(float2(length(flatX), length(flatY)), float2(1.0e-4));
    frame.right = flatX / frame.metres.x;
    frame.up = flatY / frame.metres.y;
    frame.normal = normal;
    frame.toView = float3(dot(toView, frame.right), dot(toView, frame.up), dot(toView, normal));
    return frame;
}

/// 1 where `value` is below `edge`, softened over a pixel.
float below(float value, float edge) {
    const float wide = max(fwidth(value), 1.0e-5);
    return saturate((edge - value) / wide + 0.5);
}

/// Bars that repeat once per unit and fill `share` of it, fading to their average where they are finer than pixels.
float bars(float value, float share) {
    const float wide = fwidth(value);
    const float away = abs(frac(value) - 0.5) * 2.0;
    const float bar = saturate((share - away) / max(2.0 * wide, 1.0e-4) + 0.5);
    return lerp(bar, share, saturate(wide * 2.0 - 0.6));
}

/// How much of the second colour a livery shows at `rest`. `breadth` is how wide the bodywork is against that of a car,
/// and `size` how large what is drawn on it is.
float liveryAt(uint livery, float3 rest, float2 heights, float breadth, float size) {
    const float side = abs(rest.x);
    if (livery == 1u) {
        return 1.0 - below(rest.y, heights.y);
    }
    if (livery == 2u) {
        return below(rest.y, heights.x);
    }
    if (livery == 3u) {
        return below(abs(side - 0.19 * breadth), 0.105 * breadth);
    }
    const float isSide = 1.0 - below(side, 0.45 * breadth);
    if (livery == 4u) {
        const float low = (heights.x - rest.y) / size;
        return isSide * max(below(abs(low - 0.17), 0.045), below(abs(low - 0.245), 0.008));
    }
    if (livery == 5u) {
        const float2 square = float2(rest.z, heights.x - 0.06 * size - rest.y) / (0.085 * size);
        const float inside = below(abs(square.y - 1.0), 1.0);
        const float2 wide = max(fwidth(square), float2(1.0e-4));
        const float2 wave = (abs(frac(square * 0.5) - 0.5) * 4.0 - 1.0) / (2.0 * wide);
        const float2 sides = clamp(wave, float2(-1.0), float2(1.0));
        return isSide * inside * (0.5 - 0.5 * sides.x * sides.y);
    }
    if (livery == 6u) {
        const float edge = rest.z - heights.x + 0.75 * (rest.y - heights.y);
        return max(below(edge, 0.0), below(abs(edge - 0.34 * size), 0.09 * size));
    }
    if (livery == 7u) {
        const float3 at = rest * float3(0.95, 0.95, 0.62) / size;
        const float blotch = vehicleNoise(at + 5.0) + 0.22 * vehicleNoise(at * 3.1 + 11.0);
        return 1.0 - below(blotch, 0.61);
    }
    return 0.0;
}

/// The joints between the sheets that an aircraft is covered with, and the rivets along them. `place` is in metres on
/// it. `pattern` is 1 for large sheets, 2 for small ones and 0 for none.
void drawSheets(inout VehicleSurface surface, float2 place, uint pattern) {
    if (pattern == 0u) {
        return;
    }
    const float2 sheet = pattern == 1u ? float2(1.62, 1.18) : float2(0.74, 0.52);
    const float row = floor(place.y / sheet.y);
    const float2 at = float2(place.x + sheet.x * 0.5 * (row - 2.0 * floor(0.5 * row)), place.y);
    const float2 away = sheet * (0.5 - abs(frac(at / sheet) - 0.5));
    const float2 wide = max(fwidth(place), float2(1.0e-5));
    const float half = pattern == 1u ? 0.0035 : 0.0022;
    const float2 joint = saturate((half - away) / wide + 0.5) * saturate(2.0 * half / wide);
    surface.albedo *= 1.0 - 0.62 * max(joint.x, joint.y);
    const float tone = vehicleHash(float3(floor(at.x / sheet.x), row, 3.0));
    surface.albedo *= 0.972 + 0.056 * tone;
#if !VEHICLE_LEAN
    const float fineness = saturate(1.6 - 260.0 * max(wide.x, wide.y));
    if (fineness > 0.0) {
        const float2 along = 0.028 * (0.5 - abs(frac(at / 0.028) - 0.5));
        const float2 dots = float2(length(float2(away.x - 0.014, along.y)), length(float2(away.y - 0.014, along.x)));
        const float rivet = 1.0 - smoothstep(0.0022, 0.0034, min(dots.x, dots.y));
        surface.albedo *= 1.0 - 0.30 * rivet * fineness;
    }
#endif
}

void drawPaint(inout VehicleSurface surface, VehicleVaryings input, float3 toView, float4 state) {
    const int row = int(input.look.z);
    const float3 rest = input.rest.xyz;
    const float4 livery = vehicleTable.Load(int3(COLUMN_LIVERY, row, 0));
    const float4 heights = vehicleTable.Load(int3(COLUMN_HEIGHTS, row, 0));
    const float4 paint = vehicleTable.Load(int3(COLUMN_PAINT, row, 0));
    surface.albedo = lerp(surface.albedo, livery.rgb, liveryAt(uint(livery.w + 0.5), rest, heights.xy, heights.w, paint.z));
    drawSheets(surface, input.place.xy, input.look.y);
    const float facing = saturate(dot(surface.normal, toView));
    surface.albedo *= lerp(1.0, 0.45 + 0.75 * facing, 0.8 * paint.x);
    if (paint.y > 0.0) {
        const float3 shifted = lerp(surface.albedo.gbr, surface.albedo.brg, facing);
        surface.albedo = lerp(surface.albedo, shifted, paint.y * (1.0 - facing) * 0.7);
    }
#if !VEHICLE_LEAN
    const float glitter = paint.x * saturate(1.5 - 700.0 * length(fwidth(rest)));
    if (glitter > 0.0) {
        const float3 cell = floor(rest * 900.0);
        const float3 tilt = float3(vehicleHash(cell), vehicleHash(cell + 17.0), vehicleHash(cell + 41.0)) - 0.5;
        surface.albedo *= 1.0 + glitter * 0.7 * tilt.x;
        surface.roughness = saturate(surface.roughness + glitter * 0.15 * tilt.y);
    }
#endif
    const float wear = state.y;
    const float crumpled = input.rest.w;
    if (wear > 0.0 || crumpled > 0.0) {
        const float faded = wear * (0.35 + 0.4 * vehicleNoise(rest * 3.0));
        const float grey = dot(surface.albedo, float3(0.3, 0.6, 0.1));
        surface.albedo = lerp(surface.albedo, lerp(surface.albedo, float3(grey), 0.4) * 1.15 + 0.02, faded);
        surface.coat *= 1.0 - 0.75 * faded;
        surface.roughness = lerp(surface.roughness, 0.6, faded);
        const float chips = vehicleNoise(rest * float3(83.0, 97.0, 71.0)) * 0.5 + vehicleNoise(rest * 9.0) * 0.5;
        const float missing = saturate(wear * 0.62 + crumpled * 0.08);
        const float bare = smoothstep(1.0 - missing, 1.08 - missing, chips + 0.16);
        const float rusty = wear * vehicleNoise(rest * 14.0 + 3.0);
        surface.albedo = lerp(surface.albedo, lerp(PRIMER_COLOUR, RUST_COLOUR, saturate(rusty * 1.8)), bare);
        surface.coat *= 1.0 - bare;
        surface.metalness *= 1.0 - bare;
        surface.roughness = lerp(surface.roughness, 0.65, bare);
    }
}

/// `normal`, turned as that of a surface which stands out by a height that changes by `rise` from pixel to pixel, across
/// and down the picture.
float3 bentNormal(float3 normal, float3 world, float2 rise) {
    const float3 across = ddx(world);
    const float3 down = ddy(world);
    const float3 first = cross(down, normal);
    const float3 second = cross(normal, across);
    const float area = dot(across, first);
    const float3 change = first * rise.x + second * rise.y;
    return normalize(normal * max(abs(area), 1.0e-12) - change * sign(area));
}

/// How the outside is scratched at a pixel.
struct Scraped {
    /// How scratched it is, from 0 to 1.
    float amount;
    /// The place on its side in metres, along the scratches and across them.
    float2 place;
    /// How much deeper the dent of the scratches gets along each axis.
    float3 slope;
};

/// What the tile `tile` holds for the side that a pixel at `rest` faces.
Scraped scrapedAt(uint tile, int row, float3 rest) {
    const float3 corner = vehicleTable.Load(int3(COLUMN_LATTICE, row, 0)).xyz;
    const float3 size = float3(LATTICE - 1) / vehicleTable.Load(int3(COLUMN_CELLS, row, 0)).xyz;
    const float3 at = rest - corner;
    const float3 facing = abs(cross(ddx(rest), ddy(rest)));
    float3 right = float3(0.0, 0.0, 1.0);
    float3 up = float3(0.0, 1.0, 0.0);
    float4 area = float4(at.x > 0.5 * size.x ? 0.0 : 128.0, 0.0, 128.0, 64.0);
    if (facing.y > max(facing.x, facing.z)) {
        up = float3(1.0, 0.0, 0.0);
        area = float4(0.0, 64.0, 128.0, 64.0);
    } else if (facing.z > facing.x) {
        right = float3(1.0, 0.0, 0.0);
        area = float4(at.z > 0.5 * size.z ? 128.0 : 192.0, 64.0, 64.0, 64.0);
    }
    const float2 metres = float2(dot(at, right), dot(at, up));
    const float2 texel = float2(dot(size, right), dot(size, up)) / area.zw;
    const float2 inside = clamp(metres / texel, float2(0.5), area.zw - 0.5);
    uint width;
    uint height;
    scrapeAtlas.GetDimensions(width, height);
    const float2 origin = area.xy + float2(0.0, float(tile - 1u) * TILE.y);
    const float2 whole = 1.0 / float2(float(width), float(height));
    const float4 found = scrapeAtlas.SampleLevel(scrapeSampler, (origin + inside) * whole, 0.0);
    Scraped scraped;
    scraped.amount = found.z;
    const float2 twice = found.xy * 2.0 - 1.0;
    const float angle = floor(0.5 * atan2(twice.y, twice.x) * (12.0 / JUNK_PI) + 0.5) * (JUNK_PI / 12.0);
    const float2 way = float2(cos(angle), sin(angle));
    scraped.place = float2(dot(metres, way), dot(metres, float2(-way.y, way.x)));
    scraped.slope = float3(0.0);
#if !VEHICLE_LEAN
    const float2 beside = float2(2.0, 0.0);
    const float across = scrapeAtlas.SampleLevel(scrapeSampler, (origin + inside + beside.xy) * whole, 0.0).w -
                         scrapeAtlas.SampleLevel(scrapeSampler, (origin + inside - beside.xy) * whole, 0.0).w;
    const float upwards = scrapeAtlas.SampleLevel(scrapeSampler, (origin + inside + beside.yx) * whole, 0.0).w -
                          scrapeAtlas.SampleLevel(scrapeSampler, (origin + inside - beside.yx) * whole, 0.0).w;
    scraped.slope = (0.25 * DEEPEST_SCRAPE) * (right * (across / texel.x) + up * (upwards / texel.y));
#endif
    return scraped;
}

/// Scratches through the clear coat, the paint and the primer down to the metal, or into black plastic, which turns
/// grey.
void drawScratches(inout VehicleSurface surface, Scraped scraped, uint finish) {
    const float wide = length(fwidth(scraped.place));
    float streak = 0.62 * vehicleNoise(float3(scraped.place * float2(1.4, 47.0), 3.0));
#if VEHICLE_LEAN
    streak += 0.38 * lerp(0.5, vehicleNoise(float3(scraped.place * float2(3.1, 190.0), 7.0)), saturate(1.5 - 150.0 * wide));
#else
    streak += 0.22 * lerp(0.5, vehicleNoise(float3(scraped.place * float2(3.1, 190.0), 7.0)), saturate(1.5 - 150.0 * wide));
    streak += 0.16 * lerp(0.5, vehicleNoise(float3(scraped.place * float2(5.3, 560.0), 11.0)), saturate(1.5 - 450.0 * wide));
#endif
    streak = saturate((streak - 0.5) * 1.9 + 0.5);
    const float amount = scraped.amount;
    const float scuffed = smoothstep(1.0, 1.35, streak + 1.25 * amount);
    const float primed = smoothstep(1.22, 1.32, streak + 0.85 * amount);
    const float bare = smoothstep(1.40, 1.50, streak + 0.85 * amount);
    if (finish == FINISH_TRIM || finish == FINISH_GRILLE) {
        surface.albedo = lerp(surface.albedo, float3(0.085), 0.6 * scuffed + 0.4 * primed);
        surface.roughness = lerp(surface.roughness, 0.8, scuffed);
        return;
    }
    surface.albedo = lerp(surface.albedo, surface.albedo * 0.75 + 0.09, scuffed * 0.8);
    surface.albedo = lerp(surface.albedo, SCRATCHED_PRIMER, primed);
    surface.albedo = lerp(surface.albedo, BARE_METAL, bare);
    surface.metalness = lerp(surface.metalness * (1.0 - primed), 0.9, bare);
    surface.coat *= 1.0 - max(0.9 * scuffed, primed);
    surface.roughness = lerp(lerp(surface.roughness, 0.55, scuffed), 0.36, bare);
}

/// Cracks the paint of crumpled metal along its creases, where `crease` is 0.
void drawCreases(inout VehicleSurface surface, float crease, float folded, float3 rest) {
    const float pixel = length(fwidth(rest));
    const float away = crease / max(fwidth(crease), 1.0e-5) * pixel;
    const float flaked = vehicleNoise(rest * 31.0);
    const float wide = 0.002 + 0.007 * saturate(flaked * 2.0 - 0.8) * folded;
    const float cracked = (1.0 - smoothstep(wide, wide + 0.001 + pixel, away)) * smoothstep(0.75, 1.0, folded) *
                          smoothstep(0.48, 0.62, flaked);
    surface.albedo = lerp(surface.albedo, SCRATCHED_PRIMER, cracked);
    surface.metalness *= 1.0 - cracked;
    surface.coat *= 1.0 - cracked;
    surface.roughness = lerp(surface.roughness, 0.7, cracked);
}

void drawDirt(inout VehicleSurface surface, VehicleVaryings input, float dirt) {
    const float3 rest = input.rest.xyz;
    const float isWheel = float(input.look.w & 1u);
    const float low = lerp(saturate(1.25 - rest.y * 0.85), 0.75, isWheel);
    const float grain = vehicleNoise(rest * 6.0) * 0.55 + vehicleNoise(rest * 23.0) * 0.30 + 0.15;
    const float amount = saturate((dirt * (0.35 + 1.25 * low) + grain - 0.95) * 2.6) * saturate(dirt * 4.0);
    surface.albedo = lerp(surface.albedo, DIRT_COLOUR * (0.7 + 0.6 * grain), amount * 0.92);
    surface.coat *= 1.0 - amount;
    surface.metalness *= 1.0 - amount;
    surface.roughness = lerp(surface.roughness, 0.92, amount);
    surface.emission *= 1.0 - 0.6 * amount;
}

/// The tread of a tyre that leans into bends: `pattern` is the `Tread`, and 3 is that of a bicycle.
void drawRoundTyre(inout VehicleSurface surface, VehicleVaryings input, uint pattern) {
    const float turned = input.place.x;
    const float away = input.place.y;
    const float side = input.rest.x > 0.0 ? 0.5 : 0.0;
    float groove = 0.0;
    if (pattern == 1u) {
        const float row = turned * 13.0 + side + 1.05 * pow(away, 1.3);
        const float taper = saturate((away - 0.10) * 5.0) * saturate((0.80 - away) * 4.0);
        groove = bars(row, 0.10 * taper) * step(0.02, taper);
        const float second = row + 0.42 + 0.7 * away;
        const float shorter = saturate((away - 0.42) * 6.0) * saturate((0.90 - away) * 5.0);
        groove = max(groove, bars(second, 0.09 * shorter) * step(0.02, shorter));
    } else if (pattern == 3u) {
        const float taper = saturate((away - 0.30) * 6.0) * saturate((0.75 - away) * 6.0);
        groove = 0.5 * bars(turned * 150.0 + side, 0.30) * taper;
    } else {
        const float row = turned * (pattern == 2u ? 42.0 : 25.0) + side + 0.8 * away;
        const float taper = saturate((away - 0.08) * 8.0) * saturate((0.92 - away) * 5.0);
        groove = max(bars(row, 0.17) * taper, bars(away * 2.6 + 0.12, 0.13) * step(away, 0.75));
    }
    const float rings = bars(away * 11.0, 0.12) * smoothstep(0.80, 0.94, away) * 0.5;
    surface.shade *= 1.0 - 0.7 * groove;
    surface.albedo *= (1.0 - 0.6 * groove) * (1.0 + rings);
}

/// The pattern of a tyre: blocks on its tread and rings on its walls. `pattern` is the `Tread`.
void drawTyre(inout VehicleSurface surface, VehicleVaryings input, uint pattern) {
    const float across = input.rest.x;
    if (pattern >= 4u) {
        drawRoundTyre(surface, input, pattern - 4u);
        return;
    }
    const float radius = length(input.rest.yz);
    const float isTread = 1.0 - smoothstep(0.45, 0.80, input.place.y);
    const float blocks = pattern == 2u ? 44.0 : pattern == 1u ? 58.0 : 76.0;
    const float lean = pattern == 1u ? 46.0 : pattern == 2u ? 14.0 : 22.0;
    const float cuts = bars(input.place.x * blocks + abs(across) * lean, pattern == 2u ? 0.30 : 0.16);
    const float grooves = bars(across * (pattern == 2u ? 18.0 : 27.0) + 0.25, pattern == 1u ? 0.18 : 0.22);
    const float groove = max(cuts * (pattern == 0u ? 0.7 : 1.0), grooves) * isTread;
    const float rings = bars(radius * 85.0, 0.10) * smoothstep(0.90, 0.99, input.place.y) * 0.35;
    surface.shade *= 1.0 - 0.75 * groove;
    surface.albedo *= (1.0 - 0.65 * groove) * (1.0 + rings);
}

/// Metals other than plain steel. `pattern` is the `Metal`.
void drawMetal(inout VehicleSurface surface, VehicleVaryings input, uint pattern) {
    const float3 rest = input.rest.xyz;
    if (pattern == 1u) {
        surface.albedo = float3(0.60, 0.61, 0.62);
        surface.metalness = 0.85;
        surface.roughness = 0.40;
    } else if (pattern == 2u) {
        surface.albedo = float3(0.72, 0.42, 0.10);
        surface.metalness = 1.0;
        surface.roughness = 0.30;
    } else if (pattern == 3u) {
        surface.albedo = float3(0.020);
        surface.metalness = 0.0;
        surface.roughness = 0.46;
        surface.coat = 0.25;
    } else if (pattern == 4u) {
        const float heat = vehicleNoise(rest * 7.0) * 0.7 + vehicleNoise(rest * 23.0) * 0.3;
        surface.albedo = lerp(float3(0.50, 0.40, 0.28), float3(0.24, 0.20, 0.26), smoothstep(0.35, 0.65, heat));
        surface.metalness = 0.95;
        surface.roughness = 0.34;
    } else if (pattern == 5u) {
        const float links = input.place.x / 0.0127;
        const float wide = length(fwidth(float2(links, input.place.y)));
        const float2 at = float2(frac(links) - 0.5, 0.5 * input.place.y);
        const float isOuter = step(0.5, frac(0.5 * links));
        const float waist = 0.30 + 0.55 * at.x * at.x;
        const float plate = below(abs(at.y), waist);
        const float pin = below(length(float2(0.5 - abs(at.x), at.y * 0.8)), 0.13);
        const float seen = lerp(plate, 0.72, saturate(wide * 1.6 - 0.4));
        surface.albedo = lerp(float3(0.30, 0.27, 0.22), float3(0.50, 0.47, 0.42), isOuter) * lerp(1.0, 1.7, pin);
        surface.albedo *= lerp(0.12, 1.0, seen);
        surface.metalness = 0.7;
        surface.roughness = 0.42;
        surface.shade *= lerp(0.35, 1.0, seen);
    } else if (pattern == 6u) {
        const float radius = length(rest.yz);
        const float ring = floor(radius / 0.0088);
        const float round = (atan2(rest.z, rest.y) / 6.2831853) * 48.0 + 0.37 * ring;
        const float along = (frac(round) - 0.5) * 6.2831853 * radius / 48.0;
        const float2 at = float2(along, (frac(radius / 0.0088) - 0.5) * 0.0088);
        const float hole = below(length(at), 0.0026) * saturate(1.4 - 260.0 * length(fwidth(rest)));
        surface.albedo = lerp(float3(0.56), float3(0.015), hole);
        surface.metalness = lerp(0.95, 0.0, hole);
        surface.roughness = 0.30;
        surface.shade *= 1.0 - 0.7 * hole;
    } else if (pattern == 7u) {
        surface.albedo = float3(0.36, 0.36, 0.35);
        surface.metalness = 0.55;
        surface.roughness = 0.58;
#if !VEHICLE_LEAN
        const float grain = vehicleNoise(rest * 900.0) * saturate(1.3 - 500.0 * length(fwidth(rest)));
        surface.albedo *= 1.08 - 0.30 * grain;
#endif
    }
}

/// Something inside a lamp.
struct LampPiece {
    /// Along the axes of the place and along the normal of the cover.
    float3 normal;
    /// How much of the light from around it mirrors.
    float3 tint;
    float roughness;
    /// How brightly it shines when the lamp is on.
    float glow;
};

/// The light that `piece` mirrors.
float3 mirroredBy(LampPiece piece, PlaceFrame frame, float3 world, float3 toView) {
    const float3 normal =
        normalize(frame.right * piece.normal.x + frame.up * piece.normal.y + frame.normal * piece.normal.z);
    const float roughness = vehicleEvenRoughness(piece.roughness, normal);
    const float normalDotView = max(dot(normal, toView), 1.0e-3);
    float3 mirrored = junkReflectedRadiance(reflect(-toView, normal), roughness);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        float3 toLight;
        const float3 incident = junkIncidentLight(junkFrame.lights[index], world, toLight);
        const float normalDotLight = dot(normal, toLight);
        if (normalDotLight > 0.0) {
            const float normalDotHalf = saturate(dot(normal, normalize(toLight + toView)));
            const float shine = vehicleHighlight(roughness, normalDotLight, normalDotView, normalDotHalf);
            mirrored += incident * (normalDotLight * min(shine, 30.0));
        }
    }
    return mirrored * piece.tint;
}

/// How far `at` is from the middle of a round shape of half a unit's size, or of a square one with round corners.
float awayIn(float2 at, bool isSquare) {
    const float2 squares = at * at;
    return isSquare ? sqrt(sqrt(dot(squares, squares))) : length(at);
}

/// A ball of glass in a barrel with a ring of metal around it. `slope` is how far the look moves sideways on its way
/// one unit into the lamp.
LampPiece lensAt(float2 at, float2 slope, float3 toView, bool isSquare) {
    LampPiece piece;
    const float away = awayIn(at, isSquare);
    const float2 outwards = at / max(length(at), 1.0e-3);
    if (away > LENS_RING) {
        const float lean = clamp((away - 0.5 - 0.5 * LENS_RING) / (0.5 - 0.5 * LENS_RING), -0.95, 0.95);
        piece.normal = float3(outwards * lean, sqrt(1.0 - lean * lean));
        piece.tint = float3(0.42, 0.43, 0.45) * below(abs(lean), 0.9);
        piece.roughness = 0.20;
        piece.glow = 0.0;
        return piece;
    }
    const float a = dot(slope, slope) + 1.0;
    const float b = LENS_BACK - dot(at, slope);
    const float c = dot(at, at) + LENS_BACK * LENS_BACK - LENS_BALL * LENS_BALL;
    const float root = b * b - a * c;
    const float depth = (b - sqrt(max(root, 0.0))) / a;
    const float2 glass = at - slope * depth;
    const float inside = awayIn(glass, isSquare);
    if (root > 0.0 && inside < LENS_BARREL) {
        piece.normal = float3(glass, LENS_BACK - depth) / LENS_BALL;
        const float fresnel = vehicleFresnel(saturate(dot(piece.normal, toView)));
        const float upturned = smoothstep(0.55, -0.75, glass.y);
        const float3 seen = float3(0.10, 0.12, 0.15) + float3(0.20, 0.24, 0.30) * upturned;
        piece.tint = (seen + 0.7 * fresnel) * below(inside, LENS_BARREL - 0.04);
        piece.roughness = 0.06;
        piece.glow = 1.3;
        return piece;
    }
    piece.normal = normalize(float3(-outwards, 0.35));
    piece.tint = float3(0.10, 0.10, 0.11);
    piece.roughness = 0.35;
    piece.glow = 0.25;
    return piece;
}

/// A bowl of chrome with a shield in front of its bulb, behind glass with `flutes` upright ribs. `aspect` is how much
/// wider than high it is.
LampPiece bowlAt(float2 at, float2 slope, float aspect, float flutes) {
    LampPiece piece;
    const float2 stretch = float2(max(aspect, 1.0), 1.0);
    const float2 shield = (at - slope * 0.35) * stretch;
    const float2 near = at - slope * BOWL_DEPTH * (1.0 - saturate(dot(at, at)));
    const float2 hit = at - slope * BOWL_DEPTH * (1.0 - saturate(dot(near, near)));
    const float away = length(shield) / BOWL_SHIELD;
    if (away < 1.0) {
        piece.normal = float3(shield / BOWL_SHIELD, sqrt(1.0 - away * away));
        piece.tint = float3(0.55, 0.56, 0.58) * below(away, 0.88);
        piece.roughness = 0.15;
        piece.glow = 1.4;
        return piece;
    }
    const float fine = saturate(1.6 - 3.0 * fwidth(at.x * flutes));
    const float rib = sin(at.x * flutes * 2.0 * JUNK_PI) * 0.22 * fine;
    piece.normal = normalize(float3(-hit * (1.8 * BOWL_DEPTH), 1.0) + float3(rib, 0.0, 0.0));
    piece.tint = float3(0.50, 0.51, 0.53) * (0.35 + 0.65 * smoothstep(1.0, 1.7, away));
    piece.roughness = 0.24;
    piece.glow = 0.45 + 0.35 * saturate(1.4 - length(hit * stretch));
    return piece;
}

/// The black inside of a lamp with lenses: its walls and the ribs at its back. `slope` is how far the look moves
/// sideways on its way one metre into the lamp.
LampPiece housingAt(float2 at, float2 slope, float2 metres) {
    LampPiece piece;
    const float2 away = 1.0 - at * -sign(slope);
    const float2 reach = max(away, float2(0.0)) / max(abs(slope), float2(1.0e-3));
    const float depth = min(min(reach.x, reach.y), LAMP_DEPTH);
    if (depth < LAMP_DEPTH) {
        const float2 wall = reach.x < reach.y ? float2(sign(slope.x), 0.0) : float2(0.0, sign(slope.y));
        piece.normal = normalize(float3(wall, 0.25));
        piece.tint = float3(0.10, 0.10, 0.11) * (0.55 + 0.45 * bars(depth * 160.0, 0.6));
    } else {
        const float ribs = at.y * 5.0;
        const float fine = saturate(1.6 - 3.0 * fwidth(ribs));
        piece.normal = normalize(float3(0.0, 0.5 * (frac(ribs) - 0.5) * fine, 1.0));
        piece.tint = float3(0.022, 0.023, 0.026);
    }
    piece.roughness = 0.34;
    piece.glow = 0.003;
    return piece;
}

/// Cracks the cover in front of `piece`, `at` metres from the middle of a lamp that is crumpled by `crumpled`.
void crackLamp(inout LampPiece piece, float2 at, float crumpled) {
    if (crumpled <= 0.18) {
        return;
    }
    const float2 cell = vehicleCells(at * 42.0);
    const float wide = 42.0 * length(fwidth(at));
    const float cracked = 1.0 - smoothstep(0.02, 0.07 + wide, cell.x);
    const float broken = step(cell.y, saturate((crumpled - 0.30) * 1.6));
    piece.normal = normalize(piece.normal + float3(cell.y - 0.5, 0.5 - frac(cell.y * 7.0), 0.0) * 0.5);
    piece.tint = lerp(piece.tint * (1.0 - 0.8 * broken), float3(0.6), cracked * (1.0 - broken));
    piece.roughness = lerp(piece.roughness, 0.5, max(cracked, broken));
    piece.glow *= 1.0 - broken;
}

/// How much of a strip of light is at a place `away` metres from its middle.
float stripAt(float away) {
    return below(abs(away), STRIP_HALF);
}

/// What is behind the cover of a head lamp. `pattern` is the `HeadLamps`, or a round lens, a square one or a lamp seen
/// from afar. The strips blink with `turning`.
void drawHeadLamp(inout VehicleSurface surface, VehicleVaryings input, float3 toView, float shining, float turning) {
    const float2 place = input.place.xy;
    const PlaceFrame frame = placeFrame(input.worldPosition, place, surface.normal, toView);
    const float2 slope = frame.toView.xy / max(frame.toView.z, 0.35);
    const float half = frame.metres.y;
    const uint pattern = input.look.y;
    LampPiece piece;
    float strip = 0.0;
    if (pattern <= 1u) {
        piece = bowlAt(place, slope, 1.0, 5.0);
    } else if (pattern == 2u) {
        piece = bowlAt(place, slope * half / frame.metres, frame.metres.x / half, 5.0);
    } else if (pattern == 5u || pattern == 6u) {
        piece = lensAt(place, slope, frame.toView, pattern == 6u);
    } else if (pattern == 7u) {
        piece.normal = float3(0.0, 0.0, 1.0);
        piece.tint = float3(0.10);
        piece.roughness = 0.3;
        piece.glow = 0.5;
        strip = 0.15;
    } else {
        piece = housingAt(place, slope / frame.metres, frame.metres);
        const float2 at = place - slope * STRIP_DEPTH / frame.metres;
        if (pattern == 3u) {
            strip = stripAt((at.y - 0.80) * frame.metres.y) * step(abs(at.x), 0.95);
            strip = max(strip, stripAt((at.x + 0.94) * frame.metres.x) * step(-0.70, at.y) * step(at.y, 0.80));
        } else {
            strip = stripAt((at.y + 0.76) * frame.metres.y) * step(abs(at.x), 0.92);
            strip = max(strip, stripAt((at.x - 0.90) * frame.metres.x) * step(-0.76, at.y) * step(at.y, 0.55));
        }
    }
    crackLamp(piece, place * frame.metres, input.rest.w);
    const float3 mirrored = mirroredBy(piece, frame, input.worldPosition, toView);
    const float3 white = lerp(LAMP_WHITE * (DAY_LIGHT + 0.6 * shining), AMBER * 2.5, turning);
    surface.albedo = lerp(float3(0.010), lerp(float3(0.55), AMBER * 0.5, turning), strip);
    surface.metalness = 0.0;
    surface.roughness = 0.45;
    surface.coat = 1.0;
    surface.emission = lerp(mirrored * 0.85 + LAMP_WHITE * (piece.glow * shining), white, strip);
}

/// The lens of a tail lamp. `pattern` is the `TailLamps`.
void drawTailLamp(inout VehicleSurface surface, VehicleVaryings input, float3 toView, float4 lamps, float4 signals) {
    const float2 place = input.place.xy;
    const PlaceFrame frame = placeFrame(input.worldPosition, place, surface.normal, toView);
    const float2 inside = place - frame.toView.xy / max(frame.toView.z, 0.4) * 0.018 / frame.metres;
    const uint pattern = input.look.y;
    const float edge = max(abs(inside.x), abs(inside.y));
    float tube = 0.0;
    float clear = 0.0;
    float dark = 0.0;
    if (pattern == 1u) {
        const float away = length(inside);
        tube = below(abs(away - 0.66), 0.13) + 0.6 * below(away, 0.24);
        dark = below(abs(away - 0.38), 0.10);
    } else if (pattern == 0u) {
        tube = below(abs(inside.y - 0.70), 0.13) + below(abs(inside.y + 0.12), 0.10);
        clear = below(abs(inside.y + 0.62), 0.20);
        dark = below(abs(inside.y - 0.29), 0.10);
    } else if (pattern == 4u) {
        const float ring = below(abs(max(abs(inside.x), abs(inside.y - 0.44) * 2.0) - 0.62), 0.14);
        const float foot = below(abs(inside.y + 0.72), 0.12) * step(abs(inside.x), 0.8);
        tube = max(ring, foot);
        clear = below(abs(inside.y + 0.33), 0.15);
        dark = below(max(abs(inside.x), abs(inside.y - 0.44) * 2.0), 0.46);
    } else {
        tube = below(abs(inside.y - (pattern == 3u ? 0.0 : 0.46)), pattern == 3u ? 0.30 : 0.16);
        clear = pattern == 3u ? 0.0 : below(abs(inside.y + 0.50), 0.13);
        dark = pattern == 3u ? 1.0 - tube : below(abs(inside.y), 0.16);
    }
    tube = saturate(tube) * below(edge, 0.94);
    clear *= below(edge, 0.90);
    const float cells = 0.80 + 0.20 * bars(inside.x * frame.metres.x / 0.010, 0.6);
    const float turning = input.rest.x > 0.0 ? signals.x : signals.y;
    surface.albedo = RED * lerp(0.085, 0.030, dark) + RED * (0.30 * tube * cells);
    surface.albedo = lerp(surface.albedo, float3(0.42, 0.40, 0.39) * cells, clear);
    surface.metalness = 0.0;
    surface.roughness = 0.12;
    surface.coat = 1.0;
    const float shining = lamps.y * 0.9 + lamps.z * 5.0;
    surface.emission = RED * (shining * (0.10 + tube) * (1.0 - clear)) + AMBER * (turning * 5.0 * clear);
    if (pattern == 1u || pattern == 3u) {
        surface.emission += AMBER * (turning * 5.0 * tube * step(0.55, place.x));
    }
}

/// How far `at` is inside the edge of a six-sided cell one unit wide.
float hexagonEdge(float2 at) {
    const float2 pitch = float2(1.0, 1.7320508);
    const float2 first = at - pitch * floor(at / pitch) - 0.5 * pitch;
    const float2 moved = at - 0.5 * pitch;
    const float2 second = moved - pitch * floor(moved / pitch) - 0.5 * pitch;
    const float2 near = abs(dot(first, first) < dot(second, second) ? first : second);
    return 0.5 - max(near.x, dot(near, float2(0.5, 0.8660254)));
}

/// Bars or a net of black plastic over an opening. `pattern` is the `Grille`, 0 is a bar itself, 6 the core of a
/// radiator and 7 a net of small holes.
void drawGrille(inout VehicleSurface surface, VehicleVaryings input, uint pattern) {
    if (pattern == 0u) {
        return;
    }
    const float2 metres = float2(input.rest.x, input.rest.y);
    float bar = 0.0;
    if (pattern == 3u || pattern == 4u) {
        bar = bars(metres.x / 0.026, 0.34);
    } else if (pattern == 1u || pattern == 5u || pattern == 7u) {
        const float2 cells = metres / (pattern == 5u ? float2(0.066, 0.044) : float2(pattern == 7u ? 0.0085 : 0.026));
        bar = lerp(below(hexagonEdge(cells), 0.10), 0.36, saturate(length(fwidth(cells)) * 1.4 - 0.5));
        surface.albedo = float3(0.022);
        surface.metalness = 0.0;
        surface.roughness = 0.42;
    } else if (pattern == 6u) {
        bar = max(bars(metres.x / 0.0105, 0.22), 0.55 * bars(metres.y / 0.0042, 0.40));
        surface.albedo = float3(0.10);
        surface.metalness = 0.5;
        surface.roughness = 0.5;
    } else {
        bar = bars(metres.y / 0.030, 0.36);
    }
    const float edge = max(abs(input.place.x), abs(input.place.y));
    surface.shade *= lerp(0.10, 1.0 - 0.3 * smoothstep(0.8, 1.0, edge), bar);
    surface.albedo *= lerp(0.15, 1.0, bar);
}

/// The ten digits and then sixteen letters of plates, each 5 by 7 squares: the lower four rows and the upper three,
/// from the lowest left square.
static const uint2 GLYPHS[26] = {
    uint2(0x8C62E, 0x3A31), uint2(0x2108E, 0x10C4), uint2(0x6083F, 0x3A30), uint2(0x7420F, 0x3E10),
    uint2(0x4FD08, 0x218A), uint2(0x8422E, 0x7C2F), uint2(0x7C62E, 0x3041), uint2(0x20842, 0x7E08),
    uint2(0x7462E, 0x3A31), uint2(0xF4106, 0x3A31), uint2(0xFC631, 0x3A31), uint2(0x7C62F, 0x3E31),
    uint2(0x0862E, 0x3A21), uint2(0x8C62F, 0x3E31), uint2(0x7843F, 0x7C21), uint2(0x78421, 0x7C21),
    uint2(0xFC631, 0x4631), uint2(0x19531, 0x4525), uint2(0x0843F, 0x0421), uint2(0xAC631, 0x4775),
    uint2(0xCC631, 0x4675), uint2(0x78421, 0x3E31), uint2(0x79531, 0x3E31), uint2(0x21084, 0x7C84),
    uint2(0x8C544, 0x4631), uint2(0x22A31, 0x462A)};

/// 1 on the square of a glyph and 0 beside it.
float inkAt(uint2 glyph, int2 square) {
    if (square.x < 0 || square.x > 4 || square.y < 0 || square.y > 6) {
        return 0.0;
    }
    const uint row = square.y < 4 ? glyph.x >> uint(square.y * 5) : glyph.y >> uint((square.y - 4) * 5);
    return float((row >> uint(square.x)) & 1u);
}

/// Two letters, two digits and three letters, black on white.
void drawPlate(inout VehicleSurface surface, VehicleVaryings input, float own) {
    static const float PITCH = 6.7;
    const float2 at = float2(input.place.x * 53.0 - 2.6, (1.0 - input.place.y) * 10.4 - 1.7);
    const float along = at.x > 4.0 * PITCH ? max(at.x - 2.2, 4.0 * PITCH - 0.5) : at.x;
    const float letter = floor(along / PITCH);
    const float isLetter = step(0.0, letter) * step(letter, 6.0) * step(0.0, along);
    const bool isDigit = letter == 2.0 || letter == 3.0;
    const float chance = vehicleHash(float3(letter + 1.0, floor(own * 977.0), 7.0));
    const uint2 glyph = GLYPHS[isDigit ? uint(chance * 9.99) : 10u + uint(chance * 15.99)];
    const float2 square = float2(along - letter * PITCH, at.y) - 0.5;
    const int2 corner = int2(floor(square));
    const float2 part = square - floor(square);
    const float low = lerp(inkAt(glyph, corner), inkAt(glyph, corner + int2(1, 0)), part.x);
    const float high = lerp(inkAt(glyph, corner + int2(0, 1)), inkAt(glyph, corner + int2(1, 1)), part.x);
    const float wide = length(fwidth(at));
    const float soft = clamp(wide, 0.06, 0.5);
    const float ink = smoothstep(0.5 - soft, 0.5 + soft, lerp(low, high, part.y)) * isLetter;
    const float inside = step(0.0, at.y) * step(at.y, 7.0) * isLetter;
    surface.albedo = lerp(surface.albedo, float3(0.012), lerp(ink, 0.45 * inside, saturate(wide * 0.7 - 0.4)));
}

/// The digit `digit` in the middle of a field of one unit, as light.
float digitAt(uint digit, float2 at) {
    const float2 square = (at * float2(1.0, -1.0)) * 9.0 + float2(2.5, 3.5);
    return inkAt(GLYPHS[digit], int2(floor(square)));
}

/// Two dials with numbers between them.
float3 gaugesAt(float2 place) {
    const float2 at = float2(abs(place.x - 0.5) - 0.31, (place.y - 0.5) * 0.34) / 0.155;
    const float away = length(at);
    const float angle = atan2(at.x * (place.x < 0.5 ? -1.0 : 1.0), at.y);
    const float isScale = below(abs(angle), 2.35);
    const float ticks = bars(angle * 24.0 / (2.0 * JUNK_PI) + 0.5, 0.22) * below(abs(away - 0.86), 0.07) * isScale;
    const float ring = below(abs(away - 0.98), 0.018) * isScale;
    const float reached = below(abs(away - 0.70), 0.035) * step(angle, -1.45) * isScale;
    const float needle = below(abs(angle + 1.45) * away, 0.025) * step(away, 0.86) * step(0.30, away);
    float3 light = float3(0.55, 0.65, 0.75) * (0.55 * ticks + 0.35 * ring) + float3(0.10, 0.45, 0.85) * reached;
    light += float3(1.0, 0.16, 0.05) * needle;
    const float2 centre = float2(place.x - 0.5, (place.y - 0.40) * 0.34);
    light += float3(0.85, 0.90, 0.95) * digitAt(0u, centre / 0.085) * 0.8;
    const float2 lines = float2(centre.x, place.y);
    light += float3(0.25, 0.30, 0.35) * below(abs(lines.x), 0.07) * below(abs(frac(lines.y * 9.0) - 0.5), 0.16) *
             below(abs(lines.y - 0.74), 0.11);
    return light;
}

/// A picture of a road, with a column of buttons beside it and the temperatures below.
float3 mapAt(float2 place) {
    const float isMap = step(0.13, place.x) * step(place.y, 0.84);
    const float2 grid = place * float2(9.0, 5.0);
    const float roads = max(bars(grid.x + 0.3 * grid.y, 0.06), bars(grid.y - 0.15 * grid.x, 0.08));
    const float main = below(abs(place.y - 0.30 - 0.22 * place.x), 0.022);
    const float route = below(abs(place.x - 0.50 - 0.16 * sin(place.y * 5.0)), 0.014);
    const float park = below(length((place - float2(0.80, 0.62)) * float2(1.8, 1.0)), 0.17);
    float3 light = lerp(float3(0.035, 0.050, 0.065), float3(0.020, 0.075, 0.045), park);
    light += float3(0.08, 0.10, 0.12) * roads + float3(0.35, 0.27, 0.10) * main + float3(0.10, 0.50, 0.95) * route;
    light *= isMap;
    const float2 icon = float2((place.x - 0.065) / 0.030, (frac(place.y * 5.6) - 0.5) / 0.28);
    light += float3(0.40, 0.45, 0.50) * below(max(abs(icon.x), abs(icon.y)), 1.0) * step(place.x, 0.13) *
             step(place.y, 0.88);
    const float2 low = float2(place.x - (place.x < 0.5 ? 0.25 : 0.80), place.y - 0.92);
    light += float3(0.75, 0.80, 0.85) *
             (digitAt(2u, (low + float2(0.022, 0.0)) / float2(0.055, 0.12)) +
              digitAt(1u, (low - float2(0.022, 0.0)) / float2(0.055, 0.12))) *
             0.8;
    return light;
}

/// What shows a pilot how the aircraft leans: the sky over the ground, with the speed at the left and the height at the
/// right.
float3 horizonAt(float2 place) {
    const float2 at = place - float2(0.5, 0.46);
    const float isSky = below(at.y, 0.03 * at.x);
    float3 light = lerp(float3(0.115, 0.058, 0.018), float3(0.018, 0.085, 0.22), isSky);
    light += 0.40 * below(abs(at.y - 0.03 * at.x), 0.006);
    const float rung = below(abs(frac(at.y * 9.0) - 0.5), 0.045) * below(abs(at.x), 0.09) * below(abs(at.y), 0.30);
    light += 0.30 * rung;
    light += float3(0.75, 0.60, 0.05) * below(abs(at.y), 0.012) * below(abs(abs(at.x) - 0.17), 0.055);
    const float isTape = 1.0 - below(abs(at.x), 0.33);
    const float marks = below(abs(frac(place.y * 11.0) - 0.5), 0.09) * below(abs(abs(at.x) - 0.35), 0.018);
    light = lerp(light, float3(0.012, 0.014, 0.017) + 0.42 * marks, isTape);
    const float isBox = below(abs(at.y), 0.05) * isTape * below(abs(at.x), 0.49);
    const float2 cell = float2(frac((abs(at.x) - 0.36) / 0.045) - 0.5, at.y / 0.085);
    light = lerp(light, 0.65 * digitAt(uint(floor((abs(at.x) - 0.36) / 0.045)) * 2u + 1u, cell), isBox);
    const float isRim = 1.0 - below(max(abs(place.x - 0.5), abs(place.y - 0.5)), 0.482);
    return light * (1.0 - isRim);
}

/// The state of the engines: rows of round dials with bars below them.
float3 engineAt(float2 place) {
    const float2 grid = place * float2(3.0, 3.2);
    const float2 cell = frac(grid) - 0.5;
    const float index = floor(grid.x) + 3.0 * floor(grid.y);
    if (grid.y < 2.0) {
        const float away = length(cell);
        const float angle = atan2(cell.x, -cell.y);
        const float reach = -1.2 + 2.2 * vehicleHash(float3(index, 2.0, 9.0));
        const float ring = below(abs(away - 0.36), 0.014) * step(-2.1, angle);
        const float sweep = below(away, 0.33) * step(-2.1, angle) * step(angle, reach);
        const float needle = below(abs(angle - reach) * away, 0.012) * below(away, 0.36);
        return float3(0.50) * ring + float3(0.045, 0.055, 0.06) * sweep + float3(0.10, 0.80, 0.25) * needle;
    }
    const float bar = below(abs(cell.y), 0.10) * below(abs(cell.x), 0.38);
    const float filled = step(cell.x, -0.1 + 0.4 * vehicleHash(float3(index, 5.0, 1.0)));
    return bar * lerp(float3(0.05), float3(0.05, 0.42, 0.16), filled);
}

/// The instruments. `pattern` is the `ScreenPattern`.
void drawScreen(inout VehicleSurface surface, float2 place, uint pattern) {
    float3 light;
    if (pattern == 0u) {
        light = gaugesAt(place);
    } else if (pattern == 1u) {
        light = mapAt(place);
    } else if (pattern == 2u) {
        light = horizonAt(place);
    } else {
        light = engineAt(place);
    }
    surface.emission = float3(0.004, 0.006, 0.009) + light;
}

/// The surfaces of a cabin. `pattern` is the `CabinPattern`.
void drawCabin(inout VehicleSurface surface, float3 rest, uint pattern) {
    if (pattern == 1u) {
        surface.albedo = float3(0.52, 0.51, 0.48);
        surface.roughness = 0.95;
    } else if (pattern == 2u) {
        surface.albedo = float3(0.030, 0.031, 0.034);
        surface.roughness = 0.95;
#if !VEHICLE_LEAN
        surface.albedo *= 0.55 + 0.9 * vehicleNoise(rest * 260.0);
#endif
    } else if (pattern == 3u) {
        const float grain = vehicleNoise(rest * float3(60.0, 60.0, 3.0)) * 0.6 + vehicleNoise(rest * 9.0) * 0.4;
        surface.albedo = lerp(float3(0.20, 0.13, 0.075), float3(0.34, 0.24, 0.14), grain);
        surface.roughness = 0.70;
    } else if (pattern == 4u) {
        surface.albedo = float3(0.42, 0.012, 0.010);
        surface.roughness = 0.35;
    }
}

/// The cloth or the leather of a seat, `place` in metres on it. `pattern` is the `SeatPattern`.
void drawSeat(inout VehicleSurface surface, float2 place, uint pattern) {
    if (pattern == 1u) {
        const float away = abs(frac(place.y / 0.062) - 0.5);
        surface.shade *= 1.0 - 0.55 * smoothstep(0.36, 0.50, away);
        surface.roughness = 0.85;
    } else if (pattern == 2u) {
        surface.albedo *= 0.78;
        surface.roughness = 0.46;
    }
}

/// How a kind of wood looks: the colours of its light and of its dark grain.
struct WoodLook {
    float3 light;
    float3 dark;
    /// How wide a plank is and how wide the joint beside it, in metres.
    float plank;
    float joint;
    float roughness;
    /// How thick the varnish is.
    float coat;
};

/// The values of `MakersDozen::Vehicles::Wood`, in their order.
static const WoodLook WOODS[4] = {
    {float3(0.300, 0.095, 0.030), float3(0.120, 0.030, 0.010), 0.165, 0.0016, 0.42, 1.0},
    {float3(0.560, 0.330, 0.130), float3(0.380, 0.190, 0.060), 0.220, 0.0010, 0.40, 0.9},
    {float3(0.360, 0.225, 0.115), float3(0.215, 0.125, 0.060), 0.046, 0.0045, 0.72, 0.0},
    {float3(0.330, 0.220, 0.125), float3(0.180, 0.110, 0.060), 0.122, 0.0060, 0.75, 0.0},
};

/// Planks along the first axis of `place`, in metres. `pattern` is the `Wood`.
void drawWood(inout VehicleSurface surface, float2 place, uint pattern) {
    const WoodLook wood = WOODS[min(pattern, 3u)];
    const float across = place.y / wood.plank;
    const float plank = floor(across);
    const float own = vehicleHash(float3(plank, 3.0, 11.0));
    const float2 at = place + float2(own * 7.0, own * 3.0);
    const float broad = vehicleNoise(float3(at.x * 0.9, at.y * 22.0, own * 9.0));
    const float fine = vehicleNoise(float3(at.x * 3.5, at.y * 260.0, 4.0));
    const float seen = saturate(1.6 - 240.0 * length(fwidth(place)));
    const float grain = saturate(0.75 * broad + lerp(0.5, fine, seen) * 0.45 - 0.10);
    surface.albedo = lerp(wood.dark, wood.light, grain) * (0.82 + 0.36 * own);
    const float share = wood.joint / wood.plank;
    const float gap = bars(across + 0.5, 1.0 - share);
    surface.albedo = lerp(float3(0.012, 0.011, 0.010), surface.albedo, gap);
    surface.roughness = wood.roughness;
    surface.coat = wood.coat * gap;
}

/// The cloth of a sail. `place` is how far back and how far up it is, `first` its colour, and `second` the other one
/// with the `SailPattern`. `battens` is how many battens it has, with 32 added where they are long.
void drawSail(inout VehicleSurface surface, float2 place, float3 first, float4 second, uint battens) {
    static const float PANELS = 9.0;
    const uint pattern = uint(second.w + 0.5);
    const float up = place.y * PANELS - 0.35 * place.x;
    float share = 0.0;
    if (pattern == 1u) {
        share = 1.0 - below(up, PANELS * 0.62);
    } else if (pattern == 2u) {
        share = bars(up * 0.5, 0.5);
    } else if (pattern == 3u) {
        const float2 away = float2(1.0 - place.x, place.y * 2.6) + 0.02;
        share = bars(atan2(away.y, away.x) * 5.5, 0.5);
    }
    surface.albedo = lerp(first, second.rgb, share);
    const float wide = max(fwidth(up), 1.0e-4);
    const float seam = saturate(1.0 - abs(frac(up + 0.5) - 0.5) / max(0.045, wide)) * saturate(0.09 / wide);
    const float2 corner = float2(min(place.x, 1.0 - place.x), min(place.y, 1.0 - place.y) * 2.2);
    const float patch = 1.0 - smoothstep(0.095, 0.105, length(corner));
    const float hem = 1.0 - smoothstep(0.012, 0.016, min(corner.x, 1.6 * corner.y));
    const float count = float(battens & 31u);
    const float step = place.y * (count + 1.0);
    const float batten = round(step);
    const float fine = max(fwidth(step), 1.0e-4);
    const float half = 0.0045 * (count + 1.0);
    const float across = saturate((half - abs(step - batten)) / fine + 0.5) * saturate(2.0 * half / fine);
    const float reach = (battens & 32u) != 0u ? 1.0 : smoothstep(0.52, 0.54, place.x);
    const bool isBatten = batten > 0.5 && batten < count + 0.5;
    const float pocket = isBatten ? across * reach : 0.0;
    const float thick = max(max(0.8 * seam, patch), max(hem, 1.6 * pocket));
    surface.albedo *= 1.0 - 0.10 * thick;
    surface.roughness = 0.72;
    surface.metalness = 0.0;
    surface.coat = 0.0;
    surface.through = 0.55 * (1.0 - 0.55 * thick);
}

/// The lamps that others see a vehicle by. `pattern` is the `MakersDozen::Vehicles::Signal`, `flashes` how brightly
/// the beacons shine at the left and the right, and `steady` how brightly the lamps do that shine all night.
void drawSignal(inout VehicleSurface surface, uint pattern, float2 flashes, float steady) {
    static const float3 COLOURS[8] = {
        BEACON_BLUE, BEACON_BLUE, float3(1.0, 0.03, 0.02), float3(1.0),
        float3(1.0, 0.03, 0.02), float3(0.02, 1.0, 0.25), float3(1.0), float3(1.0, 0.95, 0.86)};
    const float3 colour = COLOURS[min(pattern, 7u)];
    const bool isFlashing = pattern < 4u;
    const float shining = isFlashing ? (pattern == 1u || pattern == 2u ? flashes.x : flashes.y) : steady;
    if (pattern > 1u) {
        surface.albedo = 0.02 + 0.45 * colour;
    }
    surface.emission = colour * (shining * (pattern == 7u ? 16.0 : 9.0) + 0.02);
}

VehicleSurface surfaceAt(VehicleVaryings input, float3 toView) {
    const int row = int(input.look.z);
    const uint finish = input.look.x;
    const float4 colour = vehicleTable.Load(int3(int(finish) * 2, row, 0));
    const float4 nature = vehicleTable.Load(int3(int(finish) * 2 + 1, row, 0));
    const float4 state = vehicleTable.Load(int3(COLUMN_STATE, row, 0));
    VehicleSurface surface;
    surface.albedo = colour.rgb;
    surface.metalness = colour.w;
    surface.roughness = nature.x;
    surface.coat = nature.y;
    surface.normal = normalize(input.worldNormal);
    surface.emission = float3(0.0);
    surface.shade = input.place.z;
    surface.through = 0.0;
    const uint tile = input.look.w >> 1u;
    const float folded = vehicleFolded(input.rest.w);
    float height = 0.0;
    float crease = 1.0;
    if (folded > 0.0) {
        height = vehicleFolds(input.rest.xyz, crease) * folded;
    }
    Scraped scraped;
    scraped.amount = 0.0;
    scraped.place = float2(0.0);
    scraped.slope = float3(0.0);
    if (tile > 0u) {
        scraped = scrapedAt(tile, row, input.rest.xyz);
    }
    if (tile > 0u || folded > 0.0) {
        const float2 rise = float2(
            ddx(height) - dot(scraped.slope, ddx(input.rest.xyz)),
            ddy(height) - dot(scraped.slope, ddy(input.rest.xyz)));
        surface.normal = bentNormal(surface.normal, input.worldPosition, rise);
    }
    if (finish == FINISH_PAINT) {
        drawPaint(surface, input, toView, state);
    } else if (finish == FINISH_RUBBER) {
        drawTyre(surface, input, input.look.y);
    } else if (finish == FINISH_STEEL) {
        drawMetal(surface, input, input.look.y);
    } else if (finish == FINISH_GRILLE) {
        drawGrille(surface, input, input.look.y);
    } else if (finish >= FINISH_HEAD_LAMP && finish <= FINISH_BEACON) {
        const float4 lamps = vehicleTable.Load(int3(COLUMN_LAMPS, row, 0));
        const float4 signals = vehicleTable.Load(int3(COLUMN_SIGNALS, row, 0));
        const float dark = saturate(1.0 - 1.6 * input.rest.w);
        const float turning = (input.rest.x > 0.0 ? signals.x : signals.y) * dark;
        if (finish == FINISH_HEAD_LAMP) {
            drawHeadLamp(surface, input, toView, lamps.x * 14.0 * dark, turning);
        } else if (finish == FINISH_TAIL_LAMP) {
            drawTailLamp(surface, input, toView, lamps * dark, signals * dark);
        } else if (finish == FINISH_INDICATOR) {
            surface.emission = AMBER * (turning * 6.0);
        } else if (finish == FINISH_BEACON) {
            drawSignal(surface, input.look.y, signals.zw, lamps.x);
        } else if (finish == FINISH_REVERSE_LAMP) {
            surface.emission = LAMP_WHITE * (input.look.y == 0u ? lamps.w * 6.0 * dark : 0.0);
        } else {
            surface.emission = LAMP_WHITE * (vehicleTable.Load(int3(COLUMN_HEIGHTS, row, 0)).z * 14.0);
        }
    } else if (finish == FINISH_DARK_GLASS && input.look.y == 1u) {
        const float blind = step(0.24, vehicleNoise(float3(floor(input.rest.z * 2.0) * 3.7, sign(input.rest.x), 0.5)));
        surface.emission = CABIN_LIGHT * (vehicleTable.Load(int3(COLUMN_LAMPS, row, 0)).x * (0.02 + 0.36 * blind));
    } else if (finish == FINISH_PLATE) {
        drawPlate(surface, input, state.w);
    } else if (finish == FINISH_SCREEN) {
        drawScreen(surface, input.place.xy, input.look.y);
    } else if (finish == FINISH_CABIN) {
        drawCabin(surface, input.rest.xyz, input.look.y);
    } else if (finish == FINISH_SEAT) {
        drawSeat(surface, input.place.xy, input.look.y);
    } else if (finish == FINISH_WOOD) {
        drawWood(surface, input.place.xy, input.look.y);
    } else if (finish == FINISH_SAIL) {
        drawSail(surface, input.place.xy, colour.rgb, nature, input.look.y);
    } else if (finish == FINISH_OWN) {
        const uint own = input.look.y;
        const float3 encoded =
            float3(float((own >> 16u) & 255u), float((own >> 8u) & 255u), float(own & 255u)) / 255.0;
        surface.albedo = encoded * encoded * (0.68 + 0.32 * encoded);
        drawSheets(surface, input.place.xy, own >> 24u);
    }
    const bool isMetal = finish == FINISH_PAINT || finish == FINISH_CARGO;
    if (isMetal && folded > 0.0) {
        drawCreases(surface, crease, folded, input.rest.xyz);
    }
    if (scraped.amount > 0.0 &&
        (isMetal || finish == FINISH_TRIM || finish == FINISH_BRIGHT || finish == FINISH_GRILLE)) {
        drawScratches(surface, scraped, finish);
    }
#if !VEHICLE_LEAN
    if (finish == FINISH_SEAT || finish == FINISH_TRIM || finish == FINISH_CABIN) {
        const float grain =
            vehicleNoise(input.rest.xyz * 420.0) * saturate(1.2 - 300.0 * length(fwidth(input.rest.xyz)));
        surface.albedo *= 1.0 - 0.25 * grain;
    }
#endif
    if (state.x > 0.0 && finish != FINISH_SCREEN && input.place.z > 0.62) {
        drawDirt(surface, input, state.x);
    }
    return surface;
}

/// Leaves out the pixels of another level of detail last, because its neighbours tell how much the surface turns within
/// a pixel.
[shader("fragment")]
float4 fragmentMain(VehicleVaryings input) : SV_Target0 {
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const VehicleSurface surface = surfaceAt(input, toView);
    const float3 coatNormal = normalize(input.worldNormal);
    const float3 normal = surface.normal;
    const float normalDotView = max(dot(normal, toView), 1.0e-3);
    const float roughness = vehicleEvenRoughness(max(surface.roughness, 0.05), normal);
    const float coatRoughness = vehicleEvenRoughness(0.05, normal);
    const float3 albedo = surface.albedo * (1.0 - surface.metalness);
    const float3 reflectance = lerp(float3(0.04), surface.albedo, surface.metalness);
    const float coatShare = surface.coat * (0.04 + 0.96 * vehicleFresnel(normalDotView));
    const float under = 1.0 - coatShare;

    float3 diffuse = float3(0.0);
    float3 highlights = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight light = junkFrame.lights[index];
        float3 toLight;
        const float3 incident = junkIncidentLight(light, input.worldPosition, toLight);
        const float normalDotLight = dot(normal, toLight);
        if (normalDotLight < 0.0 && surface.through > 0.0) {
            diffuse += incident * (-normalDotLight * surface.through *
                                   junkLightShadow(light, input.worldPosition, -coatNormal));
        }
        if (normalDotLight > 0.0 && surface.shade >= 0.3) {
            const float3 arriving =
                incident * (normalDotLight * junkLightShadow(light, input.worldPosition, coatNormal));
            const float3 halfway = normalize(toLight + toView);
            const float normalDotHalf = saturate(dot(normal, halfway));
            const float fresnel = vehicleFresnel(dot(toView, halfway));
            const float shine = min(vehicleHighlight(roughness, normalDotLight, normalDotView, normalDotHalf), 60.0);
            diffuse += arriving * under;
            highlights += arriving * (shine * under) * (reflectance + (1.0 - reflectance) * fresnel);
            if (surface.coat > 0.0) {
                const float gloss =
                    min(vehicleHighlight(coatRoughness, normalDotLight, normalDotView, normalDotHalf), 400.0);
                highlights += arriving * (gloss * surface.coat * (0.04 + 0.96 * fresnel));
            }
        }
    }
    const float3 mirrorWay = reflect(-toView, normal);
    const float seen = surface.shade * surface.shade;
    float3 mirrored = junkReflectedRadiance(mirrorWay, roughness) *
                      junkEnvironmentBrdf(reflectance, roughness, normalDotView) * (under * seen);
    if (surface.coat > 0.0) {
        mirrored += junkReflectedRadiance(mirrorWay, coatRoughness) * (coatShare * seen);
    }
    const float3 ambient = junkAmbientLight(normal) * (surface.shade * under);
#if JUNK_LOD_FADE
    if (!junkLodFadeKeeps(input.position)) {
        discard;
    }
#endif
    return junkOutputColor(albedo * (diffuse / JUNK_PI + ambient) + highlights + mirrored + surface.emission, 1.0);
}
