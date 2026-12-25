/// \file
/// Paints a scar into the skin, with the light and dark its relief has where light comes from above.

#include "SkinMark.slang"

/// As `MakersDozen::Creator::ScarKind`.
static const int CUT = 1;
static const int SURGERY = 2;
static const int TEAR = 3;
static const int KELOID = 4;
static const int CLAW = 5;
static const int BURN = 6;
static const int PUNCTURE = 7;

/// What a scar does to the skin at a place.
struct Scarred {
    /// How much of the skin there is scar tissue.
    float cover;
    /// How far that stands out, or is sunk in below 0.
    float height;
    /// How sore the skin beside it is while it is fresh.
    float sore;
};

float random(float2 cell) {
    const float3 mixed = frac(float3(cell.xyx) * float3(0.1031, 0.1030, 0.0973));
    const float3 more = mixed + dot(mixed, mixed.yzx + 33.33);
    return frac((more.x + more.y) * more.z);
}

/// Smooth noise from 0 to 1 whose bumps are 1 apart.
float noise(float2 at) {
    const float2 cell = floor(at);
    const float2 within = at - cell;
    const float2 eased = within * within * (3.0 - 2.0 * within);
    return lerp(
        lerp(random(cell), random(cell + float2(1.0, 0.0)), eased.x),
        lerp(random(cell + float2(0.0, 1.0)), random(cell + float2(1.0, 1.0)), eased.x), eased.y);
}

/// Rough noise from -1 to 1.
float rough(float2 at) {
    return (noise(at) + 0.5 * noise(at * 2.1 + 7.3) + 0.25 * noise(at * 4.3 + 3.1)) * (2.0 / 1.75) - 1.0;
}

/// A band around a line that runs `along` from -1 to 1, `half` wide to either side in its middle, seen `away` from
/// the line by someone who can tell apart what is `finest`.
Scarred band(float along, float away, float half, float finest) {
    const float width = half * sqrt(saturate(1.0 - along * along)) + 0.35 * finest;
    const float across = abs(away) / width;
    const float ends = 1.0 - smoothstep(0.92, 1.0, abs(along));
    Scarred scar;
    scar.cover = (1.0 - smoothstep(0.55, 1.0 + finest / width, across)) * ends * saturate(half / finest * 1.6);
    scar.height = (saturate(1.0 - across * across) - 0.35 * exp(-pow(across - 1.25, 2.0) * 9.0)) * ends;
    scar.sore = exp(-across * across * 0.10) * ends;
    return scar;
}

Scarred stitched(float2 place, float along, float reach, float half, float finest) {
    Scarred scar = band(along, place.y, half, finest);
    const float every = 0.009;
    const float cell = round(place.x / every);
    const float2 beside = float2(place.x - cell * every, abs(place.y) - max(half * 2.6, 0.0042));
    const float isStitched = step(abs(cell * every), reach - every * 0.6);
    const float knot = (1.0 - smoothstep(0.0007, 0.0007 + 1.4 * finest, length(beside))) * isStitched;
    const float thread =
        (1.0 - smoothstep(0.0002, 0.0002 + 1.2 * finest, abs(beside.x))) * step(beside.y, 0.0) * isStitched;
    scar.cover = max(scar.cover, max(knot * 0.85, thread * 0.35));
    scar.height -= knot * 0.7;
    return scar;
}

/// Four cuts side by side, drawn by one hand.
Scarred clawed(float2 place, float reach, float half, float seed, float finest) {
    const float apart = reach * 0.42;
    const float index = clamp(round(place.y / apart + 1.5), 0.0, 3.0);
    const float own = random(float2(index, seed * 91.0));
    const float run = reach * (0.72 + 0.28 * sin((index + 0.7) * 0.9));
    const float along = (place.x + (own - 0.5) * 0.3 * reach) / run;
    const float bend = (index - 1.5) * apart + 0.10 * reach * along * along + 0.02 * reach * (own - 0.5);
    const float ragged = rough(float2(place.x * 260.0, index * 9.0 + seed * 31.0)) * 0.0007;
    return band(along, place.y - bend + ragged, half * (0.7 + 0.6 * own), finest);
}

/// Skin that burned and healed in ropes with pits between them.
Scarred burned(float2 place, float reach, float seed) {
    const float2 at = place * 140.0 + seed * 57.0;
    const float edge = length(place) / reach + 0.34 * rough(place / reach * 1.7 + seed * 23.0);
    const float2 warped = at + 1.3 * float2(noise(at * 0.7 + 5.0), noise(at * 0.7 + 19.0));
    const float ropes = 1.0 - abs(2.0 * noise(warped) - 1.0);
    const float finer = 1.0 - abs(2.0 * noise(warped * 2.3 + 11.0) - 1.0);
    Scarred scar;
    scar.cover = (1.0 - smoothstep(0.62, 0.86, edge)) * (0.62 + 0.38 * noise(at * 0.45));
    scar.height = (ropes * 0.75 + finer * 0.35 - 0.45) * (1.0 - smoothstep(0.55, 0.85, edge));
    scar.sore = 1.0 - smoothstep(0.70, 1.05, edge);
    return scar;
}

/// A hole that closed and drew the skin around it together.
Scarred punctured(float2 place, float reach, float seed) {
    const float angle = atan2(place.y, place.x);
    const float away = length(place) / reach * (1.0 + 0.12 * rough(float2(angle * 1.3, seed * 17.0)));
    const float folds = 0.5 + 0.5 * sin(angle * 9.0 + 3.0 * noise(float2(angle * 2.0, seed * 41.0)));
    Scarred scar;
    scar.cover = 1.0 - smoothstep(0.60, 0.88, away);
    scar.height = smoothstep(0.15, 0.55, away) * (1.0 - smoothstep(0.62, 0.95, away)) * (0.65 + 0.35 * folds) -
                  0.9 * (1.0 - smoothstep(0.0, 0.42, away));
    scar.sore = 1.0 - smoothstep(0.7, 1.25, away);
    return scar;
}

Scarred pitted(float2 place, float reach, float width, float seed) {
    const float every = 0.0052;
    const float2 at = place / every;
    const float2 cell = floor(at);
    const float spread = 1.0 - smoothstep(0.55, 1.0, length(place) / reach);
    float deepest = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const float2 other = cell + float2(x, y);
            const float2 key = other + seed * 131.0;
            const float2 middle = other + 0.2 + 0.6 * float2(random(key), random(key + 17.0));
            const float size = (0.10 + 0.34 * random(key + 5.0)) * (0.6 + 0.8 * width);
            const float isThere = step(random(key + 9.0), spread * 0.75);
            deepest = max(deepest, isThere * (1.0 - smoothstep(size * 0.45, size, length(at - middle))));
        }
    }
    Scarred scar;
    scar.cover = deepest * 0.75;
    scar.height = -deepest;
    scar.sore = spread * 0.5;
    return scar;
}

Scarred scarAt(float2 place, float finest) {
    const int kind = int(mark.look.z + 0.5);
    const float seed = mark.look.w;
    const float width = mark.look.y;
    const float reach = mark.print.lies.z * 0.5;
    const float along = place.x / reach;
    const float half = lerp(0.0006, 0.0050, width * width);
    const float sway = rough(float2(place.x * 60.0, seed * 13.0));
    const float bend = reach * 0.05 * (noise(float2(along * 1.4 + 9.0, seed * 29.0)) - 0.5) * 2.0;
    if (kind == SURGERY) {
        return stitched(float2(place.x, place.y - bend * 0.4), along, reach, half * 0.8, finest);
    }
    if (kind == TEAR) {
        const float torn = rough(float2(place.x * 110.0, seed * 37.0)) * 0.0032 + sway * reach * 0.05;
        const float breadth = half * (1.0 + 1.5 * noise(float2(place.x * 230.0, seed * 7.0)));
        return band(along, place.y - bend - torn, breadth, finest);
    }
    if (kind == KELOID) {
        const float lumps = 1.0 + 0.55 * rough(float2(place.x * 95.0, seed * 19.0));
        Scarred scar = band(along, place.y - bend, (half + 0.0016) * 1.5 * lumps, finest);
        scar.height *= 1.5;
        return scar;
    }
    if (kind == CLAW) {
        return clawed(place, reach, half * 0.8, seed, finest);
    }
    if (kind == BURN) {
        return burned(place, reach, seed);
    }
    if (kind == PUNCTURE) {
        return punctured(place, reach, seed);
    }
    if (kind > PUNCTURE) {
        return pitted(place, reach, width, seed);
    }
    return band(along, place.y - bend, half * (0.85 + 0.35 * sway), finest);
}

/// How red skin gets around a fresh wound, and in it; and how pale one heals.
static const float3 SORE = float3(1.02, 0.66, 0.62);
static const float3 RAW = float3(0.60, 0.17, 0.14);
static const float3 SCABBED = float3(0.26, 0.045, 0.035);
static const float3 PALE = float3(1.13, 1.06, 1.05);
static const float PALES = 0.30;
/// How much brighter skin is that faces up, for how much it rises over the finest detail, and how much brighter what
/// stands out is.
static const float LIT = 0.36;
static const float RELIEF = 0.10;

/// The place on the print from what is on the skin at `place`.
float2 onScar(float2 place) {
    const float2 turned = inPrint(mark.print, place);
    return float2(turned.x * sign(mark.print.turn.z), turned.y);
}

[shader("fragment")]
float4 fragmentMain(MarkVaryings input) : SV_Target0 {
    const float finest = max(length(fwidth(input.place)) * 0.7, 1.0e-4);
    const Scarred scar = scarAt(onScar(input.place), finest);
    const float2 step = float2(0.0, finest);
    const float rises =
        scarAt(onScar(input.place + step), finest).height - scarAt(onScar(input.place - step), finest).height;
    const float fresh = pow(1.0 - mark.look.x, 1.5);
    const float mottled = noise(input.place * 420.0 + mark.look.w * 61.0);
    const float3 skin = bareSkin(input.uv);
    const float grey = dot(skin, float3(0.30, 0.59, 0.11));
    const float3 healed = lerp(skin, float3(grey) * float3(1.20, 0.96, 0.88), PALES) * PALE * (0.95 + 0.10 * mottled);
    const float scab = saturate(scar.cover * 1.6 - 0.75) * smoothstep(0.35, 0.75, mottled) * fresh;
    const float3 raw = lerp(skin * RAW, skin * SCABBED, scab);
    const float3 tissue = lerp(healed, raw, fresh);
    const float3 around = skin * lerp(float3(1.0), SORE, scar.sore * fresh * 0.8);
    const float3 colour = lerp(around, tissue, scar.cover) * max(1.0 + RELIEF * scar.height + LIT * rises, 0.25);
    const float shown =
        saturate(max(scar.cover, max(scar.sore * fresh, (abs(scar.height) + abs(rises)) * 2.0))) * mark.print.colour.a;
    return float4(withHair(colour, input.uv).rgb * shown, shown);
}
