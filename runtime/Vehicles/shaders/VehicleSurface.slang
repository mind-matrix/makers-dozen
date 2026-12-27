/// \file
/// Everything on a vehicle that light does not pass: paint with its clear coat, trim, tyres, rims, lamps and seats.
/// Which of them a vertex belongs to, and which vehicle an instance is, tells the colours to look up in the table.

#include "VehicleTable.slang"

/// The values of `MakersDozen::Vehicles::Finish` that are drawn in a way of their own.
static const uint FINISH_PAINT = 0;
static const uint FINISH_TRIM = 1;
static const uint FINISH_GRILLE = 8;
static const uint FINISH_HEAD_LAMP = 9;
static const uint FINISH_TAIL_LAMP = 10;
static const uint FINISH_INDICATOR = 11;
static const uint FINISH_REVERSE_LAMP = 12;
static const uint FINISH_WORK_LAMP = 13;
static const uint FINISH_BEACON = 14;
static const uint FINISH_PLATE = 15;
static const uint FINISH_SEAT = 19;
static const uint FINISH_SCREEN = 21;

static const float3 DIRT_COLOUR = float3(0.115, 0.080, 0.050);
static const float3 PRIMER_COLOUR = float3(0.17, 0.165, 0.16);
static const float3 RUST_COLOUR = float3(0.17, 0.062, 0.022);
static const float3 AMBER = float3(1.0, 0.30, 0.02);
static const float3 RED = float3(1.0, 0.020, 0.012);
static const float3 LAMP_WHITE = float3(1.0, 0.95, 0.86);
static const float3 BEACON_BLUE = float3(0.03, 0.12, 1.0);
/// How deep a head lamp is, in metres.
static const float LAMP_DEPTH = 0.045;

struct VehicleSurface {
    float3 albedo;
    float metalness;
    float roughness;
    /// How much of a clear coat lies over it.
    float coat;
    float3 normal;
    float3 emission;
    float shade;
};

/// How the place on a part lies in the world at a pixel.
struct PlaceFrame {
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
    PlaceFrame frame;
    frame.metres = max(float2(length(alongX), length(alongY)), float2(1.0e-4));
    frame.toView =
        float3(dot(toView, alongX / frame.metres.x), dot(toView, alongY / frame.metres.y), dot(toView, normal));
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

/// How much of the second colour a livery shows at `rest`.
float liveryAt(uint livery, float3 rest, float2 heights) {
    const float side = abs(rest.x);
    if (livery == 1u) {
        return 1.0 - below(rest.y, heights.y);
    }
    if (livery == 2u) {
        return below(rest.y, heights.x);
    }
    if (livery == 3u) {
        return below(abs(side - 0.19), 0.105);
    }
    const float isSide = 1.0 - below(side, 0.45);
    if (livery == 4u) {
        const float low = heights.x - rest.y;
        return isSide * max(below(abs(low - 0.17), 0.045), below(abs(low - 0.245), 0.008));
    }
    if (livery == 5u) {
        const float2 square = float2(rest.z, heights.x - 0.06 - rest.y) / 0.085;
        const float inside = below(abs(square.y - 1.0), 1.0);
        const float2 wide = max(fwidth(square), float2(1.0e-4));
        const float2 wave = (abs(frac(square * 0.5) - 0.5) * 4.0 - 1.0) / (2.0 * wide);
        const float2 sides = clamp(wave, float2(-1.0), float2(1.0));
        return isSide * inside * (0.5 - 0.5 * sides.x * sides.y);
    }
    return 0.0;
}

void drawPaint(inout VehicleSurface surface, VehicleVaryings input, float3 toView, float4 state) {
    const int row = int(input.look.z);
    const float3 rest = input.rest.xyz;
    const float4 livery = vehicleTable.Load(int3(COLUMN_LIVERY, row, 0));
    const float4 heights = vehicleTable.Load(int3(COLUMN_HEIGHTS, row, 0));
    const float4 paint = vehicleTable.Load(int3(COLUMN_PAINT, row, 0));
    surface.albedo = lerp(surface.albedo, livery.rgb, liveryAt(uint(livery.w + 0.5), rest, heights.xy));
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
        surface.albedo *= 1.0 + glitter * 1.6 * tilt.x;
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
        const float chips = vehicleNoise(rest * float3(37.0, 61.0, 23.0)) * 0.6 + vehicleNoise(rest * 9.0) * 0.4;
        const float scratches = vehicleNoise(rest * float3(150.0, 190.0, 11.0) + vehicleNoise(rest * 5.0) * 3.0);
        const float missing = saturate(wear * 0.62 + crumpled * 0.24);
        const float bare = max(
            smoothstep(1.0 - missing, 1.08 - missing, chips + 0.16),
            smoothstep(0.35, 1.0, crumpled) * smoothstep(0.68, 0.76, scratches) * 0.6);
        const float rusty = wear * vehicleNoise(rest * 14.0 + 3.0);
        surface.albedo = lerp(surface.albedo, lerp(PRIMER_COLOUR, RUST_COLOUR, saturate(rusty * 1.8)), bare);
        surface.coat *= 1.0 - bare;
        surface.metalness *= 1.0 - bare;
        surface.roughness = lerp(surface.roughness, 0.65, bare);
    }
}

/// Bends the normal of crumpled metal into facets.
float3 crumpledNormal(float3 normal, float3 rest, float crumpled) {
    const float3 coarse = float3(
        vehicleNoise(rest * 11.0), vehicleNoise(rest * 11.0 + 19.0), vehicleNoise(rest * 11.0 + 37.0));
    const float3 fine = float3(
        vehicleNoise(rest * 29.0 + 5.0), vehicleNoise(rest * 29.0 + 23.0), vehicleNoise(rest * 29.0 + 43.0));
    return normalize(normal + ((coarse - 0.5) * 1.1 + (fine - 0.5) * 0.5) * saturate(crumpled * 1.4));
}

void drawDirt(inout VehicleSurface surface, VehicleVaryings input, float dirt) {
    const float3 rest = input.rest.xyz;
    const float isWheel = float(input.look.w);
    const float low = lerp(saturate(1.25 - rest.y * 0.85), 0.75, isWheel);
    const float grain = vehicleNoise(rest * 6.0) * 0.55 + vehicleNoise(rest * 23.0) * 0.30 + 0.15;
    const float amount = saturate((dirt * (0.35 + 1.25 * low) + grain - 0.95) * 2.6) * saturate(dirt * 4.0);
    surface.albedo = lerp(surface.albedo, DIRT_COLOUR * (0.7 + 0.6 * grain), amount * 0.92);
    surface.coat *= 1.0 - amount;
    surface.metalness *= 1.0 - amount;
    surface.roughness = lerp(surface.roughness, 0.92, amount);
    surface.emission *= 1.0 - 0.6 * amount;
}

/// The pattern of a tyre: blocks on its tread and rings on its walls. `pattern` is the `Tread`.
void drawTyre(inout VehicleSurface surface, VehicleVaryings input, uint pattern) {
    const float across = input.rest.x;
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

/// What is behind the lens of a head lamp. `pattern` is the `HeadLamps`.
void drawHeadLamp(inout VehicleSurface surface, VehicleVaryings input, float3 toView, float shining) {
    const float2 place = input.place.xy;
    const PlaceFrame frame = placeFrame(input.worldPosition, place, surface.normal, toView);
#if VEHICLE_LEAN
    const float2 inside = place;
#else
    const float2 inside = place - frame.toView.xy / max(frame.toView.z, 0.35) * LAMP_DEPTH / frame.metres;
#endif
    const uint pattern = input.look.y;
    const float aspect = frame.metres.x / frame.metres.y;
    float glow = 0.0;
    float mirror = 0.0;
    float ribs = 0.0;
    if (pattern <= 1u) {
        const float away = length(inside);
        mirror = saturate(1.10 - 0.8 * away);
        glow = below(away, 0.22) * 1.4 + 0.35 * saturate(1.0 - away);
        ribs = bars(atan2(inside.y, inside.x) * 24.0 / (2.0 * JUNK_PI), 0.5);
    } else if (pattern == 2u) {
        const float away = length(inside * float2(aspect, 1.0));
        mirror = 0.85;
        glow = below(away, 0.30) * 1.2 + 0.30 * saturate(1.2 - away);
        ribs = bars(inside.x * 9.0, 0.5);
    } else {
        const float cells = pattern == 3u ? 3.0 : 2.0;
        const float along = (inside.x * 0.80 + 1.0) * 0.5 * cells;
        const float2 cell =
            float2((frac(along) - 0.5) * 2.0 * aspect * 0.8 / cells, inside.y + (pattern == 3u ? 0.0 : 0.10));
        const float away = pattern == 3u ? max(abs(cell.x) * 0.75, abs(cell.y)) : length(cell) * 1.15;
        const float isInside = step(0.0, along) * step(along, cells);
        const float lens = isInside * below(away, 0.42);
        const float ring = isInside * below(abs(away - 0.52), 0.09);
        const float strip = below(abs(length(place * float2(0.97, 1.0)) - 0.86), 0.06) * step(place.y, 0.15);
        mirror = 0.05 + 0.90 * ring + 0.35 * lens * saturate(1.0 - 2.0 * away) + 0.55 * strip;
        glow = max(lens * 1.2, strip * 0.55);
        ribs = 1.0;
    }
    surface.albedo = lerp(float3(0.035, 0.036, 0.040), float3(0.66, 0.68, 0.71) * (0.7 + 0.3 * ribs), mirror);
    surface.metalness = 0.9 * mirror;
    surface.roughness = 0.24;
    surface.coat = 1.0;
    surface.emission = LAMP_WHITE * (glow * shining);
}

/// The lens of a tail lamp. `pattern` is the `TailLamps`.
void drawTailLamp(inout VehicleSurface surface, VehicleVaryings input, float3 toView, float4 lamps, float4 signals) {
    const float2 place = input.place.xy;
    const PlaceFrame frame = placeFrame(input.worldPosition, place, surface.normal, toView);
    const float2 inside = place - frame.toView.xy / max(frame.toView.z, 0.4) * 0.018 / frame.metres;
    const uint pattern = input.look.y;
    float glow = 0.35;
    if (pattern == 1u) {
        const float away = length(inside);
        glow = below(abs(away - 0.62), 0.16) + 0.5 * below(away, 0.22);
    } else if (pattern == 0u || pattern == 4u) {
        glow = bars(inside.y * frame.metres.y / 0.022, 0.62);
    } else {
        glow = below(abs(inside.y), 0.42) * (0.8 + 0.2 * bars(inside.x * frame.metres.x / 0.016, 0.6));
    }
    const float rest = pattern == 1u || pattern == 3u ? 0.0 : pattern == 4u ? step(0.55, place.y) : step(0.45, place.x);
    const float turning = input.rest.x > 0.0 ? signals.x : signals.y;
    const float3 lens = lerp(RED, AMBER, rest);
    surface.albedo = lens * lerp(0.10, 0.26, glow);
    surface.metalness = 0.0;
    surface.roughness = 0.12;
    surface.coat = 1.0;
    const float shining = lerp(lamps.y * 0.9 + lamps.z * 5.0, turning * 5.0 + lamps.y * 0.12, rest);
    surface.emission = lens * (shining * (0.12 + glow));
}

/// Bars or a net over an opening. `pattern` is the `Grille`.
void drawGrille(inout VehicleSurface surface, VehicleVaryings input, uint pattern) {
    const float2 metres = float2(input.rest.x, input.rest.y);
    float bar = 0.0;
    if (pattern == 3u || pattern == 4u) {
        bar = bars(metres.x / 0.026, 0.34);
    } else if (pattern == 1u) {
        const float2 slanted = float2(metres.x + metres.y, metres.x - metres.y) / 0.028;
        bar = max(bars(slanted.x, 0.24), bars(slanted.y, 0.24));
    } else {
        bar = max(bars(metres.y / 0.030, 0.36), bars(metres.x / 0.34, 0.05));
    }
    const float edge = max(abs(input.place.x), abs(input.place.y));
    surface.shade *= lerp(0.10, 1.0 - 0.3 * smoothstep(0.8, 1.0, edge), bar);
    surface.albedo *= lerp(0.15, 1.0, bar);
}

/// The letters and digits of plates, each 3 by 5 squares, from the lowest left one.
static const uint GLYPHS[16] = {
    0x7B6F, 0x4924, 0x73E7, 0x79E7, 0x49ED, 0x79CF, 0x7BCF, 0x4927,
    0x7BEF, 0x79EF, 0x5BEF, 0x3BEB, 0x7247, 0x3B6B, 0x72CF, 0x13CF};

void drawPlate(inout VehicleSurface surface, VehicleVaryings input, float own) {
    const float2 at = float2(input.place.x * 9.0 - 0.75, (1.0 - input.place.y) * 1.5 - 0.25);
    const float letter = floor(at.x / 1.08);
    const float2 square = float2(frac(at.x / 1.08) * 1.08, at.y) * float2(4.0, 5.0) - float2(0.5, 0.0);
    float ink = 0.0;
    if (letter >= 0.0 && letter < 7.0 && square.x >= 0.0 && square.x < 3.0 && square.y >= 0.0 && square.y < 5.0) {
        const uint glyph = GLYPHS[uint(vehicleHash(float3(letter + 1.0, floor(own * 977.0), 7.0)) * 15.99)];
        const uint bit = uint(square.x) + 3u * (4u - uint(square.y));
        ink = float((glyph >> bit) & 1u);
    }
    const float blur = saturate(length(fwidth(square)) * 0.6);
    surface.albedo = lerp(surface.albedo, float3(0.012), lerp(ink, 0.45 * step(0.0, letter) * step(letter, 6.0), blur));
}

/// The instruments: two dials, or a picture of a road. `pattern` tells which.
void drawScreen(inout VehicleSurface surface, float2 place, uint pattern) {
    float3 light = float3(0.004, 0.006, 0.009);
    if (pattern == 0u) {
        const float2 at = float2(abs(place.x - 0.5) - 0.24, (place.y - 0.5) * 0.30) / 0.15;
        const float away = length(at);
        const float marks = bars(atan2(at.y, at.x) * 28.0 / (2.0 * JUNK_PI), 0.3) * below(abs(away - 0.80), 0.08);
        const float needle =
            below(abs(at.x * 0.6 + at.y * 0.8), 0.03) * step(0.0, at.x * 0.8 - at.y * 0.6) * step(away, 0.72);
        light += float3(0.75, 0.85, 0.95) * marks * 0.7 + float3(1.0, 0.16, 0.05) * needle;
    } else {
        const float2 grid = place * float2(9.0, 5.0);
        const float roads = max(bars(grid.x + 0.3 * grid.y, 0.06), bars(grid.y - 0.15 * grid.x, 0.08));
        const float route = below(abs(place.x - 0.45 - 0.18 * sin(place.y * 5.0)), 0.014);
        light += float3(0.02, 0.05, 0.07) + float3(0.10, 0.16, 0.20) * roads + float3(0.10, 0.50, 0.90) * route;
    }
    surface.emission = light;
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
    if (input.rest.w > 0.01) {
        surface.normal = crumpledNormal(surface.normal, input.rest.xyz, input.rest.w);
    }
    if (finish == FINISH_PAINT) {
        drawPaint(surface, input, toView, state);
    } else if (finish == FINISH_RUBBER) {
        drawTyre(surface, input, input.look.y);
    } else if (finish == FINISH_GRILLE) {
        drawGrille(surface, input, input.look.y);
    } else if (finish >= FINISH_HEAD_LAMP && finish <= FINISH_BEACON) {
        const float4 lamps = vehicleTable.Load(int3(COLUMN_LAMPS, row, 0));
        const float4 signals = vehicleTable.Load(int3(COLUMN_SIGNALS, row, 0));
        const float dark = saturate(1.0 - 1.6 * input.rest.w);
        if (finish == FINISH_HEAD_LAMP) {
            drawHeadLamp(surface, input, toView, lamps.x * 14.0 * dark);
        } else if (finish == FINISH_TAIL_LAMP) {
            drawTailLamp(surface, input, toView, lamps * dark, signals * dark);
        } else if (finish == FINISH_INDICATOR) {
            surface.emission = AMBER * ((input.rest.x > 0.0 ? signals.x : signals.y) * 6.0 * dark);
        } else if (finish == FINISH_BEACON) {
            const float shining = input.look.y == 1u ? signals.z : signals.w;
            surface.emission = BEACON_BLUE * (shining * 9.0 + 0.02);
        } else if (finish == FINISH_REVERSE_LAMP) {
            surface.emission = LAMP_WHITE * (input.look.y == 0u ? lamps.w * 6.0 * dark : 0.0);
        } else {
            surface.emission = LAMP_WHITE * (vehicleTable.Load(int3(COLUMN_HEIGHTS, row, 0)).z * 14.0);
        }
    } else if (finish == FINISH_PLATE) {
        drawPlate(surface, input, state.w);
    } else if (finish == FINISH_SCREEN) {
        drawScreen(surface, input.place.xy, input.look.y);
    } else if (finish == FINISH_OWN) {
        const uint colour = input.look.y;
        const float3 encoded = float3(float(colour >> 16u), float((colour >> 8u) & 255u), float(colour & 255u)) / 255.0;
        surface.albedo = encoded * encoded * (0.68 + 0.32 * encoded);
    }
#if !VEHICLE_LEAN
    if (finish == FINISH_SEAT || finish == FINISH_TRIM || finish == FINISH_SEAT + 1u) {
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

[shader("fragment")]
float4 fragmentMain(VehicleVaryings input) : SV_Target0 {
#if JUNK_LOD_FADE
    if (!junkLodFadeKeeps(input.position)) {
        discard;
    }
#endif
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
    return junkOutputColor(albedo * (diffuse / JUNK_PI + ambient) + highlights + mirrored + surface.emission, 1.0);
}
