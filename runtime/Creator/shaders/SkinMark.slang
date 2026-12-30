/// \file
/// Draws a chart of the skin into its texture, for the shaders that paint a mark on it.

#pragma once

#define SKIN_MARK 1
#include "SkinTone.slang"

/// As `REACH` of `training/creator_export/skin_charts.py`, in metres.
static const float CHART_REACH = 1.0;

/// As `MakersDozen::Creator::SkinCharts::Point`.
struct ChartPoint {
    [[vk::location(0)]] float2 uv;
    [[vk::location(1)]] float2 place;
};

struct MarkVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv;
    /// On the skin from the middle of the mark, in metres.
    [[vk::location(1)]] float2 place;
};

[shader("vertex")]
MarkVaryings vertexMain(ChartPoint input) {
    MarkVaryings output;
    const float2 canvas = canvasFromSkin(mark.skin, input.uv);
    output.position = float4(canvas.x * 2.0 - 1.0, 1.0 - canvas.y * 2.0, 0.0, 1.0);
    output.uv = input.uv;
    const float2 way = input.place * CHART_REACH - mark.middle.xy;
    output.place = float2(dot(way, mark.stretch.xy), dot(way, mark.stretch.yz));
    return output;
}
