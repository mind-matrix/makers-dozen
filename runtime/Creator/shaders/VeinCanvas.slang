/// \file
/// Paints the veins a character has into the texture that `HumanSkin.slang` reads: out of two drawings with every vein
/// anyone has, it takes those of this one, as wide and as well hidden as theirs are.

#include "SkinLines.slang"
#include "SkinSurface.slang"

/// As `MakersDozen::Creator::VeinPaint`.
struct VeinPaint {
    float4 veins[MOST_LINES];
};

[[vk::binding(0, 0)]]
ConstantBuffer<VeinPaint> paint;
/// The two drawings of `training/creator_export/veins.py`.
[[vk::binding(1, 0)]]
Texture2D firstTexture;
[[vk::binding(2, 0)]]
Texture2D secondTexture;

/// How much deeper a vein lies the thinner it is: how much fuller the veins have to be for the thinnest to show than
/// for one as wide as it gets.
static const float THIN_HIDES = 0.24;
/// The same as `REACH` in `training/creator_export/veins.py`, in metres.
static const float VEIN_REACH = 0.010;
/// How far the skin over a vein rises beside it, in widths of the vein, which reach from its middle to its edge, and
/// how high it rises.
static const float VEIN_SPREADS = 2.15;
static const float VEIN_HEIGHT = 0.42;
/// The width from which on a vein rises as high as that, in metres. Narrower ones lie flat under the skin.
static const float VEIN_RAISED = 0.0021;
/// How far the colour of a vein spreads in the skin over it, in such widths and in metres.
static const float VEIN_GLOW = 1.35;
static const float VEIN_BLUR = 0.0010;
/// The narrowest vein that has all of its colour, in metres.
static const float VEIN_COLOURED = 0.0018;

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

/// The skin over one vein, as the texture holds it.
struct VeinShape {
    /// How steep the skin is over it when it is as full as it gets.
    float2 slope;
    float height;
    /// How much of its colour shows when it is that full.
    float glow;
    /// How full it has to be to show.
    float hides;

    /// The shape beside `line`, which looks as `look` tells: how wide it is and how full it has to be to show.
    __init(SkinLine line, float2 look) {
        const float width = look.x * line.strength;
        const float away = dot(line.way, line.way);
        const float beside = max(width * VEIN_SPREADS, 1.0e-5);
        const float within = saturate(1.0 - away / (beside * beside));
        const float glows = width * VEIN_GLOW + VEIN_BLUR;
        const float rise = VEIN_HEIGHT * width * smoothstep(0.0, VEIN_RAISED, width);
        slope = line.way * (4.0 * rise * within / (beside * beside));
        height = rise * within * within;
        glow = exp(-away / (glows * glows)) * saturate(width / VEIN_COLOURED);
        hides = look.y + THIN_HIDES * (1.0 - line.strength);
    }

    /// Lays `other` over the same skin: whichever is higher there shapes it, and whichever shows more colours it.
    [mutating]
    void join(VeinShape other) {
        if (other.height > height) {
            slope = other.slope;
            height = other.height;
        }
        if (other.glow > glow) {
            glow = other.glow;
            hides = other.hides;
        }
    }
};

/// rg: how steep the skin over the veins is along the tangent and the bitangent, over `STEEPEST_VEIN`, and b: how much
/// of their colour shows, both where they are as full as they get. a: how full they have to be to show, from -1 to 1.
[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    const SkinLines first = SkinLines(firstTexture, input.uv, VEIN_REACH);
    const SkinLines second = SkinLines(secondTexture, input.uv, VEIN_REACH);
    VeinShape skin = VeinShape(first.found[0], paint.veins[first.found[0].number].xy);
    skin.join(VeinShape(second.found[0], paint.veins[second.found[0].number].zw));
    for (int index = 1; index < 4; ++index) {
        skin.join(VeinShape(first.found[index], paint.veins[first.found[index].number].xy));
        skin.join(VeinShape(second.found[index], paint.veins[second.found[index].number].zw));
    }
    return float4((skin.slope / STEEPEST_VEIN * 127.0 + 128.0) / 255.0, skin.glow, saturate(skin.hides * 0.5 + 0.5));
}
