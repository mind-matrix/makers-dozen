/// \file
/// Paints the relief of a character's skin and how rough it is into the texture that `HumanSkin.slang` reads: creases,
/// the crinkles of old skin, the folds of a face, and what its colour tells. The texture of the head, which clothes
/// never cover and which moves little, holds its muscles and veins as well.

#include "SkinSurface.slang"
#include "SkinWear.slang"

[[vk::binding(0, 0)]]
ConstantBuffer<SkinPaint> paint;
[[vk::binding(1, 0)]]
Texture2D colourTexture;
[[vk::binding(2, 0)]]
Texture2D crinklesTexture;
[[vk::binding(3, 0)]]
Texture2D linesTexture;
[[vk::binding(4, 0)]]
Texture2D zonesTexture;
[[vk::binding(5, 0)]]
Texture2D finishTexture;
[[vk::binding(6, 0)]]
Texture2D definitionTexture;
[[vk::binding(7, 0)]]
Texture2D veinTexture;
[[vk::binding(8, 0)]]
Texture2D placesTexture;
[[vk::binding(9, 0)]]
Texture2D cloudsTexture;
[[vk::binding(10, 0)]]
SamplerState linearSampler;

/// How much larger the crinkles are than their tile, on the body and on the head.
static const float2 CRINKLE_SCALES = float2(3.4, 1.25);
/// How many steps the slopes in their tile have where they rise by their height from one texel to the next, as
/// `MakersDozen::Creator::grainSlopes` makes them.
static const float CRINKLE_STEPS = 2.0 * 2.4 * 255.0;
/// How high the lines across the lips are, in metres, and how much smoother lips and nails are than skin.
static const float LIP_HEIGHT = 0.00016;
static const float LIP_SMOOTHER = 0.13;
static const float NAIL_SMOOTHER = 0.24;
/// How much rougher the skin is in the depth of a crease.
static const float CREASE_ROUGHER = 0.22;
/// How much the brightness changes from texel to texel, as a share of it, where skin is dyed and not uneven.
static const float DYED_CHANGE = 0.30;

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

SkinPlace placeAt(float2 canvas) {
    return placeOnCanvas(paint, canvas, placesTexture.SampleLevel(linearSampler, canvas, 0.0).rgb);
}

/// How steep crinkles `height` metres high are at a place. `rows` tells how far they run along the rows of the texture.
/// Those in their tile run along its columns.
float2 crinkleSlope(SkinPlace at, float height, float rows) {
    const float scale = at.isHead ? CRINKLE_SCALES.y : CRINKLE_SCALES.x;
    const float2 tile = at.metres / (GRAIN_METRES * scale);
    const float level = grainLevel(at, scale);
    const float2 along = crinklesTexture.SampleLevel(linearSampler, tile.yx, level).gr;
    const float2 across = crinklesTexture.SampleLevel(linearSampler, tile + 0.37, level).rg;
    const float2 steps = lerp(across, along, rows) * 255.0 - 128.0;
    return steps * (height * GRAIN_TEXELS / (CRINKLE_STEPS * GRAIN_METRES * scale * at.larger));
}

/// How steep the lines across the lips are at a place, for lines `height` metres high.
float2 lipSlope(SkinClouds clouds, SkinPlace at, float height) {
    SkinPlace right = at;
    SkinPlace down = at;
    right.metres.x += at.texel.x;
    down.metres.y += at.texel.y;
    const float here = lipHeight(clouds, at);
    return (float2(lipHeight(clouds, right), lipHeight(clouds, down)) - here) * height / at.texel;
}

float brightnessAt(float2 canvas) {
    return max(dot(colourTexture.SampleLevel(linearSampler, canvas, 0.0).rgb, float3(0.35, 0.5, 0.15)), 0.02);
}

/// How steep the skin is after the colour painted on it: what is brighter stands out, but the edges of ink do not.
float2 paintedSlope(float2 canvas, float2 texel) {
    const float2 change =
        float2(
            brightnessAt(canvas + float2(texel.x, 0.0)) - brightnessAt(canvas - float2(texel.x, 0.0)),
            brightnessAt(canvas + float2(0.0, texel.y)) - brightnessAt(canvas - float2(0.0, texel.y))) /
        brightnessAt(canvas);
    const float2 dyed = change / DYED_CHANGE;
    return change / (1.0 + dyed * dyed);
}

/// rg: how steeply the skin rises along the tangent and the bitangent, over `STEEPEST_SKIN`. b: which grain it has,
/// from furrows at 0 over none at a half to the pores of a nose, or the crinkles of an old body, at 1. a: how rough it
/// is.
[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    const SkinPlace at = placeAt(input.uv);
    if (!at.isSkin) {
        return float4(128.0 / 255.0, 128.0 / 255.0, 0.5, saturate(paint.finish.w));
    }
    const SkinClouds clouds = SkinClouds(cloudsTexture, linearSampler);
    const float2 texel = float2(paint.canvas.y);
    const float4 zones = zonesTexture.SampleLevel(linearSampler, input.uv, 0.0);
    const float4 finish = finishTexture.SampleLevel(linearSampler, input.uv, 0.0);
    const float lip = saturate(finish.b * 2.0 - 1.0);
    const float nail = saturate(finish.b * 2.0) * (1.0 - step(0.55, finish.b));
    const float smoothed = 1.0 - max(lip, nail);

    const float rows = at.isHead ? 0.5 : smoothstep(0.30, 0.70, at.rows);
    const float uneven = 0.75 + 0.55 * clouds.drifting(at.metres / 0.028 + paint.canvas.z * 5.0);
    const float crinkled = paint.folds.x * zones.g * zones.g * uneven * smoothed;
    float2 slope = float2(0.0);
    if (crinkled > 0.0) {
        slope += crinkleSlope(at, crinkled, rows);
    }
    if (lip > 0.0) {
        slope += lipSlope(clouds, at, LIP_HEIGHT * lip);
    }
    const SkinLines lines = SkinLines(linesTexture, input.uv, at.isHead ? HEAD_CREASES_REACH : CREASES_REACH);
    const Creased crease = deepestCrease(paint, lines, max(at.texel.x, at.texel.y));
    slope += crease.slope - paintedSlope(input.uv, texel) * paint.folds.z +
             (finish.rg * 255.0 - 127.0) / 127.5 * paint.folds.y * smoothed;
    if (at.isHead) {
        const float2 muscles = definitionTexture.SampleLevel(linearSampler, at.uv, 0.0).rg;
        const SkinVein vein = skinVein(veinTexture.SampleLevel(linearSampler, at.uv, 0.0), paint.veins.x);
        slope += skinMuscleSlope(muscles, paint.folds.w) + vein.slope;
    }

    const float grain =
        (at.isHead ? lerp(-paint.grain.y, paint.grain.x * zones.r, smoothstep(0.22, 0.46, zones.r)) :
                     lerp(-paint.grain.y, 1.0, saturate(paint.grain.x * zones.g))) *
        smoothed;
    const float cavity = saturate(crease.depth * DEPTH_SHADES) * crease.inside;
    const float rough = paint.finish.w + paint.blood.w * finish.a - LIP_SMOOTHER * lip - NAIL_SMOOTHER * nail +
                        CREASE_ROUGHER * cavity + 0.04 * clouds.drifting(at.metres / 0.006);
    const float2 steep = clamp(slope / STEEPEST_SKIN, -1.0, 1.0);
    return float4((steep * 127.0 + 128.0) / 255.0, saturate(grain * 0.5 + 0.5), saturate(rough));
}
