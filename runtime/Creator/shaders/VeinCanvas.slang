/// \file
/// Paints the veins a character has into the texture that `HumanSkin.slang` reads: out of two drawings with every vein
/// anyone has, it takes those of this one, as wide and as well hidden as theirs are.

static const uint MOST_VEINS = 256;

/// As `MakersDozen::Creator::VeinPaint`.
struct VeinPaint {
    float4 veins[MOST_VEINS];
};

[[vk::binding(0, 0)]]
ConstantBuffer<VeinPaint> paint;
/// rg: the way to the middle of the closest vein along the tangent and the bitangent, over `VEIN_REACH`. b: its number,
/// 0 for none. a: its width there, as a share of its widest.
[[vk::binding(1, 0)]]
Texture2D firstTexture;
[[vk::binding(2, 0)]]
Texture2D secondTexture;

/// As in `HumanSkin.slang`, in metres.
static const float VEIN_REACH = 0.008;
static const float WIDEST_VEIN = 0.004;
/// Where a vein fades from the texture, in widths from its middle.
static const float2 FADES = float2(3.3, 4.0);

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

/// The vein at a texel of a drawing: the way to it, its width over `WIDEST_VEIN`, and how much it hides.
float4 veinAt(float4 drawn, float2 look) {
    const float2 toVein = drawn.rg * (255.0 / 254.0) * 2.0 - 1.0;
    const float width = max(look.x * drawn.a, 1.0e-6);
    const float shown = 1.0 - smoothstep(FADES.x, FADES.y, length(toVein) * VEIN_REACH / width);
    return look.x > 0.0 ? float4(drawn.rg, width / WIDEST_VEIN * shown, look.y) : float4(127.0 / 255.0, 127.0 / 255.0, 0.0, 1.0);
}

/// rg: the way to the middle of the closest vein. b: its width over `WIDEST_VEIN`, fading out beside it. a: how full
/// the veins have to be for it to show.
[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    uint width;
    uint height;
    firstTexture.GetDimensions(width, height);
    const int3 texel = int3(int2(input.uv * float2(width, height)), 0);
    const float4 first = firstTexture.Load(texel);
    const float4 second = secondTexture.Load(texel);
    const float4 one = veinAt(first, paint.veins[uint(first.b * 255.0 + 0.5)].xy);
    const float4 other = veinAt(second, paint.veins[uint(second.b * 255.0 + 0.5)].zw);
    return one.b >= other.b ? one : other;
}
