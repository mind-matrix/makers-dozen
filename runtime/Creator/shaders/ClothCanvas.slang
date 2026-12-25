/// \file
/// Paints a garment into its texture: lays the design's pattern out over the garment's panels in metres, so that it has
/// one size everywhere, then adds trims and the light and dark the cloth has of itself.

#include "ClothShade.slang"

static const uint MOST_PANELS = 64;

/// As `MakersDozen::Creator::ClothPaint`.
struct ClothPaint {
    float4 colour;
    float4 pattern;
    float4 trim;
    float4 sleeves;
    float4 turn;
    float4 panels[MOST_PANELS];
};

[[vk::binding(0, 0)]]
ConstantBuffer<ClothPaint> paint;
/// r: how much of its shape is trim. b: buttons and the like. a: how light the cloth is.
[[vk::binding(1, 0)]]
Texture2D cutTexture;
/// The number of the panel at each place, over 255.
[[vk::binding(2, 0)]]
Texture2D panelTexture;
[[vk::binding(3, 0)]]
SamplerState linearSampler;

/// As `ClothPattern`.
static const int STRIPES = 1;
static const int HOOPS = 2;
static const int GINGHAM = 3;
static const int TARTAN = 4;
static const int DOTS = 5;
static const int HERRINGBONE = 6;
static const int CAMOUFLAGE = 7;
static const int FADE = 8;
static const int ARGYLE = 9;
static const int HOUNDSTOOTH = 10;
static const int CHEVRON = 11;
static const int LEOPARD = 12;

/// Where the cloth fades from one colour to the other, in metres below the chest, over how the pattern repeats.
static const float2 FADE_REACH = float2(-0.4, 2.6);
/// As `PicturePlace`.
static const float LEFT_SLEEVE = 2.0;
static const float RIGHT_SLEEVE = 3.0;

struct CanvasVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv;
};

[shader("vertex")]
CanvasVaryings vertexMain([[vk::location(0)]] float2 corner) {
    CanvasVaryings output;
    output.position = float4(corner, 0.0, 1.0);
    output.uv = float2(corner.x * 0.5 + 0.5, 0.5 - corner.y * 0.5);
    return output;
}

/// How much of a point is covered by a band `width` wide around the middle of every repeat of `along`; both are shares
/// of a repeat, as is `soft`, the size of a texel.
float band(float along, float middle, float width, float soft) {
    const float away = abs(frac(along - middle + 0.5) - 0.5);
    return saturate((width * 0.5 - away) / soft + 0.5);
}

float scattered(float2 cell) {
    const float2 mixed = frac(cell * float2(0.1031, 0.1030));
    const float folded = dot(mixed, mixed.yx + 33.33);
    return frac((mixed.x + mixed.y + 2.0 * folded) * (folded + 1.7));
}

float smoothNoise(float2 place) {
    const float2 cell = floor(place);
    const float2 share = smoothstep(0.0, 1.0, place - cell);
    return lerp(
        lerp(scattered(cell), scattered(cell + float2(1.0, 0.0)), share.x),
        lerp(scattered(cell + float2(0.0, 1.0)), scattered(cell + float2(1.0, 1.0)), share.x),
        share.y);
}

/// Blots with ragged edges, from 0 to 1.
float blots(float2 place) {
    return 0.62 * smoothNoise(place) + 0.25 * smoothNoise(place * 2.3 + 17.0) + 0.13 * smoothNoise(place * 5.1 + 5.0);
}

/// How far `place` is from the middle of the nearest of the points scattered one to a cell, and which way.
float3 nearestSpot(float2 place) {
    float3 nearest = float3(8.0, 0.0, 0.0);
    const float2 cell = floor(place);
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const float2 other = cell + float2(x, y);
            const float2 way = other + 0.5 + 0.55 * (float2(scattered(other), scattered(other + 71.0)) - 0.5) - place;
            const float away = length(way);
            nearest = away < nearest.x ? float3(away, scattered(other + 13.0), atan2(way.y, way.x)) : nearest;
        }
    }
    return nearest;
}

/// The cloth dyed `main` with its pattern at `place`, in metres.
float3 patterned(float3 main, float2 place) {
    const float3 other = paint.pattern.rgb;
    const float repeat = paint.trim.a;
    const float2 at = place / repeat;
    const float soft = max(length(fwidth(at)) * 0.7071, 1.0e-4);
    switch (int(paint.pattern.a + 0.5)) {
        case STRIPES:
            return lerp(main, other, band(at.x, 0.25, 0.36, soft));
        case HOOPS:
            return lerp(main, other, band(at.y, 0.25, 0.40, soft));
        case GINGHAM:
            return lerp(main, other, 0.5 * (band(at.x, 0.25, 0.5, soft) + band(at.y, 0.25, 0.5, soft)));
        case TARTAN: {
            const float2 wide = float2(band(at.x, 0.5, 0.42, soft), band(at.y, 0.5, 0.42, soft));
            const float2 inner = float2(
                band(at.x, 0.5, 0.09, soft) + band(at.x, 0.0, 0.05, soft),
                band(at.y, 0.5, 0.09, soft) + band(at.y, 0.0, 0.05, soft));
            const float3 warp = lerp(lerp(main, other, wide.x), paint.trim.rgb, inner.x);
            const float3 weft = lerp(lerp(main, other, wide.y), paint.trim.rgb, inner.y);
            return 0.5 * (warp + weft);
        }
        case DOTS: {
            const float2 cell = at + float2(0.5 * fmod(abs(floor(at.y)), 2.0), 0.0);
            const float2 away = frac(cell) - 0.5;
            return lerp(main, other, saturate((0.27 - length(away)) / soft + 0.5));
        }
        case HERRINGBONE: {
            const float slanted = at.y + abs(frac(at.x * 0.5) - 0.5) * 2.0;
            return lerp(main, other, band(slanted * 2.0, 0.25, 0.5, soft * 2.8) * 0.85);
        }
        case CAMOUFLAGE: {
            const float2 cell = at * float2(1.3, 1.9);
            const float3 dark = main * 0.45;
            float3 colour = lerp(main, other, smoothstep(0.50, 0.53, blots(cell)));
            colour = lerp(colour, paint.trim.rgb, smoothstep(0.60, 0.63, blots(cell + 41.0)));
            return lerp(colour, dark, smoothstep(0.62, 0.65, blots(cell * 1.4 + 83.0)));
        }
        case FADE:
            return lerp(main, other, smoothstep(FADE_REACH.x, FADE_REACH.y, at.y));
        case ARGYLE: {
            const float2 cell = at * float2(1.0, 0.6);
            const float2 slant = float2(cell.x + cell.y, cell.x - cell.y);
            const float2 inside = float2(band(slant.x, 0.5, 0.5, soft * 1.2), band(slant.y, 0.5, 0.5, soft * 1.2));
            const float lozenge = inside.x * inside.y;
            const float lines = max(band(slant.x, 0.0, 0.035, soft * 1.2), band(slant.y, 0.0, 0.035, soft * 1.2));
            return lerp(lerp(main, other, lozenge), paint.trim.rgb, lines);
        }
        case HOUNDSTOOTH: {
            const float2 threads = frac(at) * 4.0;
            const float2 dark = float2(band(at.x, 0.25, 0.5, soft), band(at.y, 0.25, 0.5, soft));
            const float twill = band((threads.x + threads.y) * 0.5, 0.5, 0.5, soft * 2.8);
            return lerp(main, other, lerp(dark.x * dark.y, max(dark.x, dark.y), dark.x == dark.y ? dark.x : twill));
        }
        case CHEVRON: {
            const float zigzag = at.y + abs(frac(at.x) - 0.5);
            return lerp(main, other, band(zigzag, 0.25, 0.5, soft * 1.5));
        }
        case LEOPARD: {
            const float3 spot = nearestSpot(at * 1.6);
            const float wobble = 0.05 * sin(spot.z * 3.0 + spot.y * 40.0);
            const float size = 0.24 + 0.10 * spot.y + wobble;
            const float edge = soft * 1.6;
            const float whole = saturate((size - spot.x) / edge + 0.5);
            const float inside = saturate((size * 0.58 - spot.x) / edge + 0.5);
            const float gap = smoothstep(0.80, 0.95, cos(spot.z - spot.y * 25.0));
            const float3 heart = lerp(main, paint.trim.rgb, 0.55);
            return lerp(lerp(main, other, whole * (1.0 - gap)), heart, inside);
        }
        default:
            return main;
    }
}

/// The colour of the cloth and, in alpha, how much of it is bare, which is all but the buttons.
[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    const float3 cut = cutAt(cutTexture.Sample(linearSampler, input.uv));
    uint width;
    uint height;
    panelTexture.GetDimensions(width, height);
    const int3 texel = int3(int2(input.uv * float2(width, height)), 0);
    const float4 panel = paint.panels[min(uint(panelTexture.Load(texel).r * 255.0 + 0.5), MOST_PANELS - 1)];
    const float2 place = input.uv * paint.colour.a + panel.xy;
    const float2 turned =
        float2(place.x * paint.turn.x + place.y * paint.turn.y, place.y * paint.turn.x - place.x * paint.turn.y);

    const bool isSleeve = panel.z == LEFT_SLEEVE || panel.z == RIGHT_SLEEVE;
    const float3 cloth = patterned(isSleeve ? paint.sleeves.rgb : paint.colour.rgb, turned);
    const float3 colour = lerp(lerp(cloth, paint.trim.rgb, cut.x), paint.trim.rgb, cut.y);
    return float4(shaded(colour, 1.0, cut.z, paint.sleeves.a * (1.0 - cut.y)), 1.0 - cut.y);
}
