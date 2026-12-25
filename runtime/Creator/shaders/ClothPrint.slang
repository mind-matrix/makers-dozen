/// \file
/// Prints one picture on a garment that `ClothCanvas.slang` has painted, blended over it. In alpha it leaves how much of
/// the cloth is still bare.

#include "ClothShade.slang"
#include "Print.slang"

static const uint MOST_PANELS = 64;

/// As `MakersDozen::Creator::ClothPrintPaint`.
struct ClothPrintPaint {
    PrintPaint print;
    /// x: how wide the texture is, in metres. y: how pale the cloth gets where it has worn off.
    float4 cloth;
    float4 panels[MOST_PANELS];
};

[[vk::binding(0, 0)]]
ConstantBuffer<ClothPrintPaint> paint;
/// As in `ClothCanvas.slang`.
[[vk::binding(1, 0)]]
Texture2D cutTexture;
[[vk::binding(2, 0)]]
Texture2D panelTexture;
[[vk::binding(3, 0)]]
Texture2D picture;
[[vk::binding(4, 0)]]
SamplerState linearSampler;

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

[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    uint width;
    uint height;
    panelTexture.GetDimensions(width, height);
    const int3 texel = int3(int2(input.uv * float2(width, height)), 0);
    const float4 panel = paint.panels[min(uint(panelTexture.Load(texel).r * 255.0 + 0.5), MOST_PANELS - 1)];
    const float4 printed =
        printedAt(paint.print, picture, linearSampler, input.uv * paint.cloth.x + panel.xy);
    const float3 cut = cutAt(cutTexture.Sample(linearSampler, input.uv));
    const float4 lies = abs(paint.print.lies.w - panel.z) < 0.5 ? printed * (1.0 - cut.y) : float4(0.0);
    return float4(shaded(lies.rgb, lies.a, cut.z, paint.cloth.y), lies.a);
}
